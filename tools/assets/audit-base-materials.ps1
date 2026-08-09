# SPDX-License-Identifier: GPL-3.0-or-later

[CmdletBinding()]
param(
    [string] $ContentDirectory,
    [string] $ResourceDirectory
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 3.0

$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
if (-not $ContentDirectory) {
    $ContentDirectory = Join-Path $repoRoot 'build-ogre14\bin\content'
}
if (-not $ResourceDirectory) {
    $ResourceDirectory = Join-Path $repoRoot 'resources'
}
$ContentDirectory = [System.IO.Path]::GetFullPath($ContentDirectory)
$ResourceDirectory = [System.IO.Path]::GetFullPath($ResourceDirectory)

$expectedArchiveDigests = @{
    # Re-pinned when the vehicle materials were ported to the RTSS
    # metallic/roughness PBR lighting stage (ROADMAP 6.2). Only the .material
    # entries changed; textures and vehicle definitions are byte-identical.
    'agora.zip'           = '3998E90020DEF97584F66FE73F15F304681DBA12FC1240CF0AB3AFE133D373EC'
    'dafsemi.zip'         = '2B30FFC3B3721FA3E2EE122D4F83BCA463F1C48296AD556BE6B17B65A90F142A'
    'simple2-terrain.zip' = '73842BC1278BF93D1CBC805923EEEFC6DB7CA012F38E671F3E5FB4BD17064AF5'
}
$expectedMeshDigests = @{
    'dashboard.mesh'   = '1A57D31A954901156F84BE3E3277778462F30B48CD6BC811B608E5FD08DF3571'
    'leftmirror.mesh'  = '22EA959D18E5A42CC8DE9129D5AFE7FF1F1FBE734EEF504B84338B7FCBEA9ACB'
    'rightmirror.mesh' = '55DD70C0AA9D5F87660A6E7F1C99E2050148AD1A317F854EAA35D3070E1FA046'
    'seat.mesh'        = '9CD72D0DF7E8572D3AAF027BC4A73CC3C206F1D462813A338158C3CC0D1217E9'
}

$errors = [System.Collections.Generic.List[string]]::new()

function Get-StreamSha256 {
    param([System.IO.Stream] $Stream)

    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        return ([System.BitConverter]::ToString($sha.ComputeHash($Stream))).Replace('-', '')
    }
    finally {
        $sha.Dispose()
    }
}

function Get-BytesSha256 {
    param([byte[]] $Bytes)

    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        return ([System.BitConverter]::ToString($sha.ComputeHash($Bytes))).Replace('-', '')
    }
    finally {
        $sha.Dispose()
    }
}

function Read-ZipEntryText {
    param([System.IO.Compression.ZipArchiveEntry] $Entry)

    $stream = $Entry.Open()
    try {
        $reader = [System.IO.StreamReader]::new($stream, [System.Text.Encoding]::UTF8, $true)
        try {
            return $reader.ReadToEnd()
        }
        finally {
            $reader.Dispose()
        }
    }
    finally {
        $stream.Dispose()
    }
}

function Get-FirstSectionDataLine {
    param(
        [string] $Text,
        [string] $Section
    )

    $lines = $Text -split "`r?`n"
    for ($index = 0; $index -lt $lines.Count; ++$index) {
        if ($lines[$index].Trim() -ine $Section) {
            continue
        }
        for ($valueIndex = $index + 1; $valueIndex -lt $lines.Count; ++$valueIndex) {
            $value = $lines[$valueIndex].Trim()
            if ($value -and -not $value.StartsWith(';') -and -not $value.StartsWith('//')) {
                return $value
            }
        }
    }
    return $null
}

function Get-MaterialBlocks {
    param(
        [string] $Text,
        [string] $Source
    )

    $blocks = [System.Collections.Generic.List[object]]::new()
    $matches = [regex]::Matches(
        $Text,
        '(?m)^[\t ]*material[\t ]+([^\s:{]+)(?:[\t ]*:[\t ]*([^\s{]+))?')
    foreach ($match in $matches) {
        $openBrace = $Text.IndexOf('{', $match.Index + $match.Length)
        if ($openBrace -lt 0) {
            continue
        }
        $depth = 0
        $closeBrace = -1
        for ($index = $openBrace; $index -lt $Text.Length; ++$index) {
            if ($Text[$index] -eq '{') {
                ++$depth
            }
            elseif ($Text[$index] -eq '}') {
                --$depth
                if ($depth -eq 0) {
                    $closeBrace = $index
                    break
                }
            }
        }
        if ($closeBrace -lt 0) {
            continue
        }
        $blocks.Add([pscustomobject]@{
            Name   = $match.Groups[1].Value
            Parent = $match.Groups[2].Value
            Source = $Source
            Text   = $Text.Substring($match.Index, $closeBrace - $match.Index + 1)
        }) | Out-Null
    }
    return $blocks
}

function Get-MeshMaterialNames {
    param([string] $Path)

    # OGRE writes each M_SUBMESH (0x4000) chunk as a little-endian chunk
    # header followed immediately by a newline-terminated material name.
    $bytes = [System.IO.File]::ReadAllBytes($Path)
    $names = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
    for ($index = 0; $index -le $bytes.Length - 7; ++$index) {
        if ($bytes[$index] -ne 0x00 -or $bytes[$index + 1] -ne 0x40) {
            continue
        }
        $chunkLength = [System.BitConverter]::ToUInt32($bytes, $index + 2)
        if ($chunkLength -lt 8 -or ($index + $chunkLength) -gt $bytes.Length) {
            continue
        }
        $end = $index + 6
        while ($end -lt ($index + $chunkLength) -and
               $end -lt ($index + 262) -and
               $bytes[$end] -ne 10 -and
               $bytes[$end] -ge 32 -and
               $bytes[$end] -le 126) {
            ++$end
        }
        if ($end -lt ($index + $chunkLength) -and $bytes[$end] -eq 10 -and $end -gt ($index + 6)) {
            $name = [System.Text.Encoding]::ASCII.GetString($bytes, $index + 6, $end - ($index + 6))
            $names.Add($name) | Out-Null
        }
    }
    return @($names | Sort-Object)
}

function Get-TextureDirectives {
    param([string] $Text)

    $textures = [System.Collections.Generic.List[object]]::new()
    $matches = [regex]::Matches($Text, '(?m)^[\t ]*(texture|cubic_texture)[\t ]+([^\s]+)(?:[\t ]+([^\s]+))?')
    foreach ($match in $matches) {
        $textures.Add([pscustomobject]@{
            Kind = $match.Groups[1].Value
            Name = $match.Groups[2].Value.Trim('"')
            Mode = $match.Groups[3].Value
        }) | Out-Null
    }
    return $textures
}

if (-not (Test-Path -LiteralPath $ContentDirectory -PathType Container)) {
    throw "Content directory does not exist: $ContentDirectory"
}
if (-not (Test-Path -LiteralPath $ResourceDirectory -PathType Container)) {
    throw "Resource directory does not exist: $ResourceDirectory"
}

Add-Type -AssemblyName System.IO.Compression.FileSystem

$archiveFiles = @(Get-ChildItem -LiteralPath $ContentDirectory -File -Filter '*.zip' | Sort-Object Name)
$actualArchiveNames = @($archiveFiles | ForEach-Object { $_.Name })
$missingArchives = @($expectedArchiveDigests.Keys | Where-Object { $_ -notin $actualArchiveNames })
$unexpectedArchives = @($actualArchiveNames | Where-Object { $_ -notin $expectedArchiveDigests.Keys })
foreach ($name in $missingArchives) {
    $errors.Add("Missing expected base-content archive '$name'.") | Out-Null
}
foreach ($name in $unexpectedArchives) {
    $errors.Add("Unexpected base-content archive '$name'; extend and re-review the audit before shipping it.") | Out-Null
}

$archiveRecords = [System.Collections.Generic.List[object]]::new()
$archiveTexts = [System.Collections.Generic.List[object]]::new()
$archiveEntryNames = @{}
$forbiddenContentFiles = [System.Collections.Generic.List[string]]::new()

foreach ($archiveFile in $archiveFiles) {
    $zip = [System.IO.Compression.ZipFile]::OpenRead($archiveFile.FullName)
    try {
        $entryNames = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
        $logicalRows = [System.Collections.Generic.List[string]]::new()
        $entries = @($zip.Entries | Where-Object { -not [string]::IsNullOrEmpty($_.Name) } | Sort-Object FullName)
        foreach ($entry in $entries) {
            $entryNames.Add($entry.FullName) | Out-Null
            $stream = $entry.Open()
            try {
                $entryDigest = Get-StreamSha256 $stream
            }
            finally {
                $stream.Dispose()
            }
            $logicalRows.Add($entry.FullName.ToLowerInvariant() + [char]0 + $entryDigest) | Out-Null

            if ($entry.FullName -match '(?i)\.(cg|program|glsl|glsles|glslang|hlsl|mesh|skeleton)$') {
                $forbiddenContentFiles.Add("$($archiveFile.Name)/$($entry.FullName)") | Out-Null
            }
            if ($entry.FullName -match '(?i)\.(material|truck|trailer|otc|terrn2|os)$') {
                $archiveTexts.Add([pscustomobject]@{
                    Archive = $archiveFile.Name
                    Entry   = $entry.FullName
                    Text    = Read-ZipEntryText $entry
                }) | Out-Null
            }
        }
        $logicalPayload = [System.Text.Encoding]::UTF8.GetBytes(($logicalRows -join "`n"))
        $logicalDigest = Get-BytesSha256 $logicalPayload
        $zipDigest = (Get-FileHash -LiteralPath $archiveFile.FullName -Algorithm SHA256).Hash
        $archiveRecords.Add([pscustomobject]@{
            Name          = $archiveFile.Name
            Entries       = $entries.Count
            Bytes         = $archiveFile.Length
            LogicalSha256 = $logicalDigest
            ZipSha256     = $zipDigest
        }) | Out-Null
        $archiveEntryNames[$archiveFile.Name] = $entryNames

        if ($expectedArchiveDigests.ContainsKey($archiveFile.Name) -and
            $expectedArchiveDigests[$archiveFile.Name] -ne $logicalDigest) {
            $errors.Add("Logical content hash changed for '$($archiveFile.Name)': $logicalDigest") | Out-Null
        }
    }
    finally {
        $zip.Dispose()
    }
}

foreach ($path in $forbiddenContentFiles) {
    $errors.Add("Forbidden shader/program/geometry payload in base content: $path") | Out-Null
}

$contentMaterialBlocks = [System.Collections.Generic.List[object]]::new()
foreach ($record in $archiveTexts | Where-Object { $_.Entry -match '(?i)\.material$' }) {
    foreach ($block in Get-MaterialBlocks $record.Text "$($record.Archive)/$($record.Entry)") {
        $contentMaterialBlocks.Add($block) | Out-Null
    }
}
$contentMaterialNames = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
foreach ($block in $contentMaterialBlocks) {
    $contentMaterialNames.Add($block.Name) | Out-Null
    if ([regex]::IsMatch($block.Text, '(?im)^\s*(vertex|fragment|geometry|compute|tessellation)_program_ref\b')) {
        $errors.Add("Base-content material '$($block.Name)' contains a GPU-program reference.") | Out-Null
    }
    foreach ($texture in Get-TextureDirectives $block.Text) {
        $sourceArchive = $block.Source.Split('/')[0]
        if (-not $archiveEntryNames[$sourceArchive].Contains($texture.Name)) {
            $errors.Add("Material '$($block.Name)' references missing local texture '$($texture.Name)'.") | Out-Null
        }
    }
}

$vehicleMaterialRefs = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
$vehicleSharedMaterialRefs = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
$vehicleMeshRefs = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
foreach ($record in $archiveTexts | Where-Object { $_.Entry -match '(?i)\.(truck|trailer)$' }) {
    $globalLine = Get-FirstSectionDataLine $record.Text 'globals'
    if (-not $globalLine) {
        $errors.Add("Vehicle '$($record.Entry)' has no globals material line.") | Out-Null
    }
    else {
        $globalParts = @($globalLine -split ',')
        if ($globalParts.Count -lt 3) {
            $errors.Add("Vehicle '$($record.Entry)' has an invalid globals material line: $globalLine") | Out-Null
        }
        else {
            $vehicleMaterialRefs.Add($globalParts[2].Trim()) | Out-Null
        }
    }
    $helpLine = Get-FirstSectionDataLine $record.Text 'help'
    if ($helpLine) {
        $vehicleMaterialRefs.Add($helpLine.Trim()) | Out-Null
    }
    foreach ($meshMatch in [regex]::Matches($record.Text, '(?i)\b([A-Za-z0-9_.-]+\.mesh)\b')) {
        $vehicleMeshRefs.Add($meshMatch.Groups[1].Value) | Out-Null
    }
    # Wheel face/band materials are named explicitly in the legacy wheel lines.
    # Excluding a preceding '-' avoids reclassifying b6b0UID-tracks/... as shared.
    foreach ($materialMatch in [regex]::Matches($record.Text, '(?i)(?<![A-Za-z0-9_-])(tracks/[A-Za-z0-9_./-]+)')) {
        $vehicleSharedMaterialRefs.Add($materialMatch.Groups[1].Value) | Out-Null
    }
}
foreach ($materialName in $vehicleMaterialRefs) {
    if (-not $contentMaterialNames.Contains($materialName)) {
        $errors.Add("Vehicle references undeclared content material '$materialName'.") | Out-Null
    }
}

$terrainLayerTextures = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
$terrainMasterRecords = @($archiveTexts | Where-Object {
    $_.Entry -match '(?i)\.otc$' -and $_.Text -match '(?im)^\s*PageFileFormat\s*='
})
foreach ($record in $terrainMasterRecords) {
    $pageMatch = [regex]::Match($record.Text, '(?im)^\s*PageFileFormat\s*=\s*([^\s#;]+)')
    if ($pageMatch.Success -and -not $archiveEntryNames[$record.Archive].Contains($pageMatch.Groups[1].Value)) {
        $errors.Add("Terrain master '$($record.Entry)' references missing page config '$($pageMatch.Groups[1].Value)'.") | Out-Null
    }
}
$terrainPageRecords = @($archiveTexts | Where-Object {
    $_.Entry -match '(?i)\.otc$' -and $_.Text -notmatch '(?im)^\s*PageFileFormat\s*='
})
foreach ($record in $terrainPageRecords) {
    $lines = @($record.Text -split "`r?`n" | ForEach-Object { $_.Trim() } | Where-Object {
        $_ -and -not $_.StartsWith(';') -and -not $_.StartsWith('//')
    })
    foreach ($line in $lines | Select-Object -Skip 2) {
        $parts = @($line -split ',')
        foreach ($partIndex in @(1, 2)) {
            if ($parts.Count -gt $partIndex -and $parts[$partIndex].Trim()) {
                $textureName = $parts[$partIndex].Trim()
                $terrainLayerTextures.Add($textureName) | Out-Null
                if (-not $archiveEntryNames[$record.Archive].Contains($textureName)) {
                    $errors.Add("Terrain page '$($record.Entry)' references missing layer texture '$textureName'.") | Out-Null
                }
            }
        }
    }
}

$sandstormMaterialRefs = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
$waterTerrains = [System.Collections.Generic.List[string]]::new()
$activeCaelumTerrains = [System.Collections.Generic.List[string]]::new()
$commentedCaelumTerrains = [System.Collections.Generic.List[string]]::new()
foreach ($record in $archiveTexts | Where-Object { $_.Entry -match '(?i)\.terrn2$' }) {
    $geometryMatch = [regex]::Match($record.Text, '(?im)^\s*GeometryConfig\s*=\s*([^\s]+)')
    if (-not $geometryMatch.Success -or -not $archiveEntryNames[$record.Archive].Contains($geometryMatch.Groups[1].Value)) {
        $errors.Add("Terrain '$($record.Entry)' has a missing or unresolved GeometryConfig.") | Out-Null
    }
    $sandstormMatch = [regex]::Match($record.Text, '(?im)^\s*SandStormCubeMap\s*=\s*([^\s]+)')
    if ($sandstormMatch.Success) {
        $sandstormMaterialRefs.Add($sandstormMatch.Groups[1].Value) | Out-Null
    }
    if ([regex]::IsMatch($record.Text, '(?im)^\s*Water\s*=\s*1\s*$')) {
        $waterTerrains.Add($record.Entry) | Out-Null
    }
    if ([regex]::IsMatch($record.Text, '(?im)^\s*CaelumConfigFile\s*=')) {
        $activeCaelumTerrains.Add($record.Entry) | Out-Null
    }
    if ([regex]::IsMatch($record.Text, '(?im)^\s*//\s*CaelumConfigFile\s*=')) {
        $commentedCaelumTerrains.Add($record.Entry) | Out-Null
    }
}

$resourceFiles = @(Get-ChildItem -LiteralPath $ResourceDirectory -File -Recurse)
$resourceFilesByName = @{}
foreach ($file in $resourceFiles) {
    if (-not $resourceFilesByName.ContainsKey($file.Name)) {
        $resourceFilesByName[$file.Name] = [System.Collections.Generic.List[string]]::new()
    }
    $resourceFilesByName[$file.Name].Add($file.FullName) | Out-Null
}

$resourceMaterials = @{}
foreach ($materialFile in $resourceFiles | Where-Object { $_.Extension -ieq '.material' }) {
    $relative = $materialFile.FullName.Substring($ResourceDirectory.TrimEnd('\').Length + 1)
    foreach ($block in Get-MaterialBlocks ([System.IO.File]::ReadAllText($materialFile.FullName)) $relative) {
        $resourceMaterials[$block.Name] = $block
    }
}

$sharedMaterialRefs = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
foreach ($meshName in $vehicleMeshRefs) {
    if (-not $expectedMeshDigests.ContainsKey($meshName)) {
        $errors.Add("Unreviewed shared vehicle mesh '$meshName'; extend the transitive audit.") | Out-Null
        continue
    }
    $meshPath = Join-Path (Join-Path $ResourceDirectory 'meshes') $meshName
    if (-not (Test-Path -LiteralPath $meshPath -PathType Leaf)) {
        $errors.Add("Missing shared vehicle mesh '$meshPath'.") | Out-Null
        continue
    }
    $meshDigest = (Get-FileHash -LiteralPath $meshPath -Algorithm SHA256).Hash
    if ($meshDigest -ne $expectedMeshDigests[$meshName]) {
        $errors.Add("Shared mesh hash changed for '$meshName': $meshDigest") | Out-Null
    }
    $meshMaterials = @(Get-MeshMaterialNames $meshPath)
    if ($meshMaterials.Count -eq 0) {
        $errors.Add("No submesh materials found in '$meshName'.") | Out-Null
    }
    foreach ($materialName in $meshMaterials) {
        $sharedMaterialRefs.Add($materialName) | Out-Null
    }
}
foreach ($materialName in $sandstormMaterialRefs) {
    $sharedMaterialRefs.Add($materialName) | Out-Null
}
foreach ($materialName in $vehicleSharedMaterialRefs) {
    $sharedMaterialRefs.Add($materialName) | Out-Null
}

foreach ($materialName in $sharedMaterialRefs) {
    if (-not $resourceMaterials.ContainsKey($materialName)) {
        $errors.Add("Shared material '$materialName' is not declared under resources.") | Out-Null
        continue
    }
    $block = $resourceMaterials[$materialName]
    if ([regex]::IsMatch($block.Text, '(?im)^\s*(vertex|fragment|geometry|compute|tessellation)_program_ref\b')) {
        $errors.Add("Audited shared material '$materialName' unexpectedly contains a GPU-program reference.") | Out-Null
    }
    foreach ($texture in Get-TextureDirectives $block.Text) {
        if ($texture.Kind -ieq 'cubic_texture' -and $texture.Mode -ieq 'separateUV') {
            $baseName = [System.IO.Path]::GetFileNameWithoutExtension($texture.Name)
            $extension = [System.IO.Path]::GetExtension($texture.Name)
            foreach ($suffix in @('bk', 'dn', 'fr', 'lf', 'rt', 'up')) {
                $faceName = $baseName + '_' + $suffix + $extension
                if (-not $resourceFilesByName.ContainsKey($faceName)) {
                    $errors.Add("Shared cubemap material '$materialName' is missing face '$faceName'.") | Out-Null
                }
            }
        }
        elseif (-not $resourceFilesByName.ContainsKey($texture.Name)) {
            $errors.Add("Shared material '$materialName' references missing texture '$($texture.Name)'.") | Out-Null
        }
    }
}

if (@($waterTerrains) -notcontains 'simple2_w.terrn2' -or $waterTerrains.Count -ne 1) {
    $errors.Add('The reviewed replacement-bound water set changed; expected only simple2_w.terrn2.') | Out-Null
}
if ($activeCaelumTerrains.Count -ne 0) {
    $errors.Add("Caelum became active in: $($activeCaelumTerrains -join ', ')") | Out-Null
}

Write-Output 'Trussline base-content material audit'
Write-Output "Content root:  $ContentDirectory"
Write-Output "Resource root: $ResourceDirectory"
Write-Output ''
$archiveRecords | Format-Table Name, Entries, Bytes, LogicalSha256, ZipSha256 -AutoSize | Out-String | Write-Output
Write-Output "Content material declarations: $($contentMaterialNames.Count) ($((@($contentMaterialNames | Sort-Object)) -join ', '))"
Write-Output "Vehicle local material refs:    $($vehicleMaterialRefs.Count) ($((@($vehicleMaterialRefs | Sort-Object)) -join ', '))"
Write-Output "Vehicle shared material refs:   $($vehicleSharedMaterialRefs.Count) ($((@($vehicleSharedMaterialRefs | Sort-Object)) -join ', '))"
Write-Output "Vehicle shared mesh references: $($vehicleMeshRefs.Count) ($((@($vehicleMeshRefs | Sort-Object)) -join ', '))"
Write-Output "Shared transitive materials:    $($sharedMaterialRefs.Count) ($((@($sharedMaterialRefs | Sort-Object)) -join ', '))"
Write-Output "Terrain layer textures:         $($terrainLayerTextures.Count) ($((@($terrainLayerTextures | Sort-Object)) -join ', '))"
Write-Output "Replacement-bound water maps:   $($waterTerrains.Count) ($($waterTerrains -join ', '))"
Write-Output "Active Caelum maps:             $($activeCaelumTerrains.Count)"
Write-Output "Commented Caelum references:    $($commentedCaelumTerrains.Count)"
Write-Output "Forbidden content payloads:     $($forbiddenContentFiles.Count)"

if ($errors.Count -gt 0) {
    Write-Error ("Material audit failed:`n - " + ($errors -join "`n - "))
    exit 1
}

Write-Output 'PASS: all three reviewed base-content archives and their active shared material dependencies resolve without content-carried shader programs or Cg.'
