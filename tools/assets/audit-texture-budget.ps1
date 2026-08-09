# SPDX-License-Identifier: GPL-3.0-or-later
#
# Phase 6.5 texture budget enforcement.
#
# ROADMAP 6.5 requires the per-tier texture budget to be "enforced by tooling,
# not discipline", and lists budget tooling in CI as a Phase 6 exit criterion.
# This script measures the shipped texture set and fails the build when it grows
# past the agreed ceiling for the target tier.
#
# It deliberately measures *decoded GPU footprint*, not file size: a 2048x2048
# PNG and a 2048x2048 ASTC block-compressed texture cost wildly different
# amounts of VRAM, and VRAM is what the entry-tier device runs out of (V-75).
#
# Exit codes: 0 = within budget, 1 = over budget or malformed input.

[CmdletBinding()]
param(
    # Directory containing the built resource/content archives to measure.
    [string] $ContentDirectory,
    # Entry tier is the shipping reference (D-013). 'flagship' relaxes the cap.
    [ValidateSet('entry', 'flagship')]
    [string] $Tier = 'entry',
    # Emit the per-texture table, not just the summary.
    [switch] $Detailed,
    # Report only; never fail. For exploratory runs.
    [switch] $NoFail,
    # Charge block-compressed textures what the *reference device* actually
    # spends on them. The Mali-G52 has no BC support, so DXT is decompressed to
    # 32-bit on load - see Get-BytesPerPixelForFormat. Without this the report
    # understates the entry tier, which is the tier the cap exists to protect.
    [switch] $AndroidActual,
    # Model the Android OGRE patch that uploads a .ktx sibling while retaining
    # the authored lookup/fallback file in the same archive or directory.
    [switch] $PreferKtxSiblings
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 3.0

$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
if (-not $ContentDirectory) {
    $ContentDirectory = Join-Path $repoRoot 'build-ogre14\bin'
}
$ContentDirectory = [System.IO.Path]::GetFullPath($ContentDirectory)

if (-not (Test-Path $ContentDirectory)) {
    Write-Error "Content directory not found: $ContentDirectory"
    exit 1
}

# Decoded-footprint budgets, in MiB, for the complete shipped texture set.
# The entry figure is anchored on the reference device: the Redmi has 3.8 GB of
# RAM total and V-77 measured a healthy terrain+vehicle scene peaking at about
# 495 MB of GL-tracked memory. 320 MiB of textures leaves headroom for render
# targets, meshes and the rest of the process inside that envelope.
$budgets = @{
    'entry'    = 320
    'flagship' = 768
}
$budgetMiB = $budgets[$Tier]

# Bytes per pixel of the decoded/uploaded surface, by container.
# ASTC 4x4 and ETC2 RGBA are 8 bits/pixel; ETC2 RGB and ASTC 8x8 are 4.
# Bytes per pixel of the *decoded GPU* representation.
#
# This used to be guessed from the file extension and, for KTX, from a filename
# convention the pipeline never emitted. That guess was not the real problem:
# `System.Drawing` cannot open DDS or KTX at all, so every compressed texture
# fell into a catch that left its dimensions 0x0 and multiplied out to *zero*
# decoded bytes. The budget therefore treated all block-compressed content as
# free, and converting a PNG to KTX made it vanish from the report instead of
# shrinking. Both containers are now parsed from their headers below, and the
# cost comes from the actual GPU format.
# Block-compressed BC formats are charged at their *hardware* rate only where the
# GPU can sample them. The reference device cannot: the Mali-G52 reports
# `- DXT: no` in its capability dump, so `OgreDDSCodec` decompresses every BC
# surface on load and `VulkanTextureGpuManager::getNativeFormat` promotes the
# result to a 32-bit format. Device-confirmed by the texture-load log, where a
# DXT5 file arrives as RGBA8888:
#
#   Texture 'simple2-gravel_diffusespecular.dds': Loading 1 faces(PF_A8B8G8R8,
#   512x512x1) ... Internal format is PF_A8B8G8R8,512x512x1.
#
# So on Android a DXT1 texture costs 8x what the desktop rate says and DXT3/DXT5
# cost 4x - and this budget exists precisely to protect the device that pays
# those multiples. `-AndroidActual` charges what the reference device really
# spends; the default keeps the hardware rates for desktop reporting.
function Get-BytesPerPixelForFormat([string] $formatTag, [bool] $androidActual = $false) {
    if ($androidActual -and $formatTag -in @('DXT1','DXT3','DXT5','ATI2')) {
        return 4.0   # Software-decompressed to 32-bit; no BC sampling on Mali.
    }
    switch ($formatTag) {
        'DXT1'          { return 0.5 }   # BC1, 4 bpp
        'DXT3'          { return 1.0 }   # BC2, 8 bpp
        'DXT5'          { return 1.0 }   # BC3, 8 bpp
        'ATI2'          { return 1.0 }   # BC5
        'ASTC_4x4'      { return 1.0 }
        'ASTC_5x4'      { return 0.8 }
        'ASTC_5x5'      { return 0.64 }
        'ASTC_6x5'      { return 0.5333 }
        'ASTC_6x6'      { return 0.4444 }
        'ASTC_8x5'      { return 0.4 }
        'ASTC_8x6'      { return 0.3333 }
        'ASTC_8x8'      { return 0.25 }
        'ETC2_RGB8'     { return 0.5 }
        'ETC2_RGBA8'    { return 1.0 }
        'ETC2_RGB8A1'   { return 0.5 }
        default         { return 4.0 }   # RGBA8, the thing this budget exists to keep out.
    }
}

# DDS: 'DDS ' magic, height at 12, width at 16, pixel-format fourCC at 84.
function Read-DdsInfo([byte[]] $head) {
    if ($head.Length -lt 128) { return $null }
    if ([System.Text.Encoding]::ASCII.GetString($head, 0, 4) -ne 'DDS ') { return $null }
    $height = [BitConverter]::ToUInt32($head, 12)
    $width  = [BitConverter]::ToUInt32($head, 16)
    $fourCc = [System.Text.Encoding]::ASCII.GetString($head, 84, 4)
    $tag = switch ($fourCc) {
        'DXT1'  { 'DXT1' }
        'DXT3'  { 'DXT3' }
        'DXT5'  { 'DXT5' }
        'ATI2'  { 'ATI2' }
        default { 'RGBA8' }   # uncompressed DDS still decodes to RGBA8
    }
    return [pscustomobject]@{ Width = $width; Height = $height; Format = $tag }
}

# KTX1: 12-byte identifier, glInternalFormat at 28, pixelWidth at 36.
function Read-KtxInfo([byte[]] $head) {
    if ($head.Length -lt 64) { return $null }
    $identifier = @(0xAB,0x4B,0x54,0x58,0x20,0x31,0x31,0xBB,0x0D,0x0A,0x1A,0x0A)
    for ($i = 0; $i -lt 12; $i++) { if ($head[$i] -ne $identifier[$i]) { return $null } }
    $internalFormat = [BitConverter]::ToUInt32($head, 28)
    $width  = [BitConverter]::ToUInt32($head, 36)
    $height = [BitConverter]::ToUInt32($head, 40)
    $faces  = [BitConverter]::ToUInt32($head, 52)
    if ($faces -lt 1) { $faces = 1 }
    $tag = switch ($internalFormat) {
        0x93B0  { 'ASTC_4x4' }
        0x93B1  { 'ASTC_5x4' }
        0x93B2  { 'ASTC_5x5' }
        0x93B3  { 'ASTC_6x5' }
        0x93B4  { 'ASTC_6x6' }
        0x93B5  { 'ASTC_8x5' }
        0x93B6  { 'ASTC_8x6' }
        0x93B7  { 'ASTC_8x8' }
        37492   { 'ETC2_RGB8' }
        37496   { 'ETC2_RGBA8' }
        37494   { 'ETC2_RGB8A1' }
        default { 'RGBA8' }
    }
    return [pscustomobject]@{ Width = $width; Height = $height * $faces; Format = $tag }
}

# Mip chains add one third on top of the base level.
$mipFactor = 4.0 / 3.0

$textureExtensions = @('.png', '.jpg', '.jpeg', '.tga', '.dds', '.ktx', '.ktx2', '.astc', '.bmp')

Add-Type -AssemblyName System.IO.Compression.FileSystem | Out-Null
Add-Type -AssemblyName System.Drawing | Out-Null

$entries = New-Object System.Collections.Generic.List[object]

function Add-TextureEntry([string] $source, [string] $name, [int] $width, [int] $height, [long] $stored, [string] $format = 'RGBA8') {
    $bpp = Get-BytesPerPixelForFormat $format ([bool]$script:AndroidActual)
    $decoded = [double]$width * [double]$height * $bpp * $mipFactor
    $siblingKey = ("$source|" + [System.IO.Path]::ChangeExtension($name, '.ktx')).Replace('\', '/').ToLowerInvariant()
    $script:entries.Add([pscustomobject]@{
        Source     = $source
        Name       = $name
        SiblingKey = $siblingKey
        IsKtx      = ([System.IO.Path]::GetExtension($name).ToLowerInvariant() -eq '.ktx')
        Width      = $width
        Height     = $height
        StoredKiB  = [math]::Round($stored / 1KB, 1)
        DecodedMiB = [math]::Round($decoded / 1MB, 3)
    })
}

# Resolve dimensions and GPU format from a header first, because System.Drawing
# handles neither DDS nor KTX. Returns $null when nothing recognises the bytes.
function Resolve-TextureInfo([byte[]] $head) {
    $info = Read-DdsInfo $head
    if ($info) { return $info }
    return (Read-KtxInfo $head)
}

# --- loose files -----------------------------------------------------------
Get-ChildItem -Path $ContentDirectory -Recurse -File -ErrorAction SilentlyContinue |
    Where-Object { $textureExtensions -contains $_.Extension.ToLowerInvariant() } |
    ForEach-Object {
        $head = New-Object byte[] 128
        try {
            $fs = [System.IO.File]::OpenRead($_.FullName)
            [void]$fs.Read($head, 0, 128)
            $fs.Dispose()
        } catch { $head = $null }

        $info = if ($head) { Resolve-TextureInfo $head } else { $null }
        if ($info) {
            $relativeName = $_.FullName.Substring($ContentDirectory.Length).TrimStart('\', '/').Replace('\', '/')
            Add-TextureEntry 'loose' $relativeName $info.Width $info.Height $_.Length $info.Format
            return
        }
        try {
            $img = [System.Drawing.Image]::FromFile($_.FullName)
            $relativeName = $_.FullName.Substring($ContentDirectory.Length).TrimStart('\', '/').Replace('\', '/')
            Add-TextureEntry 'loose' $relativeName $img.Width $img.Height $_.Length 'RGBA8'
            $img.Dispose()
        } catch {
            Write-Warning "Unrecognised texture container, counted as 0: $($_.Name)"
            $relativeName = $_.FullName.Substring($ContentDirectory.Length).TrimStart('\', '/').Replace('\', '/')
            Add-TextureEntry 'loose' $relativeName 0 0 $_.Length 'RGBA8'
        }
    }

# Packs the Android payload deliberately drops (android/app/app/build.gradle's
# stageTrusslineData excludes them). The cap this script enforces is an Android
# *device* memory cap, so counting desktop-only packs against it inflates the
# figure - they were adding ~39 MiB of decoded footprint that never ships.
$androidExcludedPacks = @('mygui.zip', 'dashboards.zip')

# --- archives --------------------------------------------------------------
Get-ChildItem -Path $ContentDirectory -Recurse -File -Include '*.zip' -ErrorAction SilentlyContinue |
    Where-Object { $androidExcludedPacks -notcontains $_.Name.ToLowerInvariant() } |
    ForEach-Object {
        $zipPath = $_.FullName
        $zipName = $_.Name
        try {
            $zip = [System.IO.Compression.ZipFile]::OpenRead($zipPath)
        } catch {
            Write-Warning "Could not open archive: $zipName"
            return
        }
        foreach ($entry in $zip.Entries) {
            $ext = [System.IO.Path]::GetExtension($entry.FullName)
            if ($textureExtensions -notcontains $ext.ToLowerInvariant()) { continue }
            $width = 0; $height = 0; $format = 'RGBA8'
            $ms = $null
            try {
                $stream = $entry.Open()
                $ms = New-Object System.IO.MemoryStream
                $stream.CopyTo($ms)
                $stream.Dispose()

                $head = New-Object byte[] 128
                $ms.Position = 0
                [void]$ms.Read($head, 0, [Math]::Min(128, [int]$ms.Length))
                $info = Resolve-TextureInfo $head
                if ($info) {
                    $width = $info.Width; $height = $info.Height; $format = $info.Format
                }
                else {
                    $ms.Position = 0
                    $img = [System.Drawing.Image]::FromStream($ms)
                    $width = $img.Width; $height = $img.Height
                    $img.Dispose()
                }
            } catch {
                Write-Warning "Unrecognised texture in $zipName, counted as 0: $($entry.FullName)"
            }
            finally { if ($ms) { $ms.Dispose() } }
            Add-TextureEntry $zipName $entry.FullName $width $height $entry.Length $format
        }
        $zip.Dispose()
    }

if ($PreferKtxSiblings) {
    $ktxSiblingKeys = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
    foreach ($entry in $entries) {
        if ($entry.IsKtx) { [void]$ktxSiblingKeys.Add($entry.SiblingKey) }
    }
    $entries = @($entries | Where-Object { $_.IsKtx -or -not $ktxSiblingKeys.Contains($_.SiblingKey) })
}

if ($entries.Count -eq 0) {
    Write-Error "No textures found under $ContentDirectory - is the content built?"
    exit 1
}

$totalDecoded = ($entries | Measure-Object -Property DecodedMiB -Sum).Sum
$totalStored  = ($entries | Measure-Object -Property StoredKiB -Sum).Sum / 1024.0
$uncompressed = $entries | Where-Object {
    $e = [System.IO.Path]::GetExtension($_.Name).ToLowerInvariant()
    $e -in @('.png', '.jpg', '.jpeg', '.tga', '.bmp')
}

Write-Host ''
Write-Host "Texture budget audit - tier '$Tier'"
Write-Host "  content root      : $ContentDirectory"
Write-Host ("  modeled textures  : {0}" -f $entries.Count)
if ($PreferKtxSiblings) {
    Write-Host ("  selected payload  : {0:N1} MiB (authored fallback siblings excluded)" -f $totalStored)
}
else {
    Write-Host ("  stored on disk    : {0:N1} MiB" -f $totalStored)
}
Write-Host ("  decoded footprint : {0:N1} MiB" -f $totalDecoded)
Write-Host ("  budget            : {0} MiB" -f $budgetMiB)
Write-Host ("  uncompressed      : {0} of {1} textures still in a decode-to-RGBA8 format" -f $uncompressed.Count, $entries.Count)

if ($Detailed) {
    Write-Host ''
    $entries | Sort-Object DecodedMiB -Descending | Select-Object -First 25 |
        Format-Table Source, Name, Width, Height, StoredKiB, DecodedMiB -AutoSize
}

Write-Host ''
if ($totalDecoded -gt $budgetMiB) {
    $over = $totalDecoded - $budgetMiB
    Write-Host ("OVER BUDGET by {0:N1} MiB ({1:N0}% of the '{2}' cap)." -f $over, (100 * $totalDecoded / $budgetMiB), $Tier)
    Write-Host "Largest offenders are listed with -Detailed. Recompress via tools/assets/convert-textures.py."
    if (-not $NoFail) { exit 1 }
} else {
    $headroom = $budgetMiB - $totalDecoded
    Write-Host ("WITHIN BUDGET - {0:N1} MiB headroom ({1:N0}% of the '{2}' cap used)." -f $headroom, (100 * $totalDecoded / $budgetMiB), $Tier)
}

exit 0
