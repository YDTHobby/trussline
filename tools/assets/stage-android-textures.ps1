# SPDX-License-Identifier: GPL-3.0-or-later
#
# Compose an Android data root whose resource packs carry block-compressed
# textures (ROADMAP 6.5).
#
# Why a separate staged root rather than converting in place: desktop D3D has no
# ASTC, and the desktop build's conan OGRE is unpatched, so the desktop payload
# must keep its authored PNG/DDS. Only the APK gets the compressed variants.
#
# The compressed file is an *addition*, not a replacement. Several OGRE
# preparation paths require the authored filename to exist before
# `Texture::readImage` gets a chance to prefer its `.ktx` sibling. Dropping
# `foo.dds` therefore makes terrain/cache preparation blank even though
# `foo.ktx` is valid. Material scripts remain untouched and the original acts
# as the lookup/fallback asset; supported Android devices upload the sibling.

[CmdletBinding()]
param(
    # Desktop build output to compose from.
    [string] $SourceRoot,
    # Converted texture trees, one subdirectory per resource or content group,
    # each with an 'astc/' tree mirroring the group's layout.
    [string] $CompressedRoot,
    # Where the composed data root is written.
    [string] $OutputRoot
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 3.0

$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
if (-not $SourceRoot)     { $SourceRoot     = Join-Path $repoRoot 'build-ogre14\bin' }
if (-not $CompressedRoot) { $CompressedRoot = Join-Path $repoRoot 'build\texcomp' }
if (-not $OutputRoot)     { $OutputRoot     = Join-Path $repoRoot 'build\android-data' }

# The pack command runs from a per-group scratch directory. Canonicalize every
# caller-provided path first so --files-from and output paths cannot become
# relative to that changed working directory.
$SourceRoot = [System.IO.Path]::GetFullPath($SourceRoot)
$CompressedRoot = [System.IO.Path]::GetFullPath($CompressedRoot)
$OutputRoot = [System.IO.Path]::GetFullPath($OutputRoot)

foreach ($p in @($SourceRoot, $CompressedRoot)) {
    if (-not (Test-Path -LiteralPath $p)) { Write-Error "missing input: $p"; exit 1 }
}

$cmake = 'cmake'

Write-Host "Staging Android data root"
Write-Host "  source     : $SourceRoot"
Write-Host "  compressed : $CompressedRoot"
Write-Host "  output     : $OutputRoot"

if (Test-Path -LiteralPath $OutputRoot) { Remove-Item -LiteralPath $OutputRoot -Recurse -Force }
New-Item -ItemType Directory -Force -Path $OutputRoot | Out-Null

# Start from the desktop payload, then overwrite the packs we recompress.
foreach ($dir in @('resources', 'content', 'languages')) {
    $src = Join-Path $SourceRoot $dir
    if (Test-Path -LiteralPath $src) {
        Copy-Item -LiteralPath $src -Destination (Join-Path $OutputRoot $dir) -Recurse -Force
    }
}

$textureExtensions = @('.png', '.jpg', '.jpeg', '.tga', '.bmp', '.dds')
$groups = Get-ChildItem -LiteralPath $CompressedRoot -Directory
$totalReplaced = 0
$totalKept = 0

foreach ($group in $groups) {
    $astcTree = Join-Path $group.FullName 'astc'
    if (-not (Test-Path -LiteralPath $astcTree)) {
        Write-Host "  ! $($group.Name): no astc/ tree, skipped"
        continue
    }
    $manifestPath = Join-Path $group.FullName 'texture-manifest.json'
    if (-not (Test-Path -LiteralPath $manifestPath)) {
        throw "$($group.Name): missing texture-manifest.json; refusing to stage possibly stale compressed outputs"
    }
    $manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
    $convertedSources = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::OrdinalIgnoreCase)
    foreach ($asset in $manifest.assets) {
        [void] $convertedSources.Add(([string] $asset.path).Replace('\', '/'))
    }

    $sourceGroupDir = $null
    $packDirectory = $null
    foreach ($candidatePackDirectory in @('resources', 'content')) {
        $candidate = Join-Path (Join-Path $repoRoot $candidatePackDirectory) $group.Name
        if (Test-Path -LiteralPath $candidate) {
            $sourceGroupDir = $candidate
            $packDirectory = $candidatePackDirectory
            break
        }
    }
    if (-not $sourceGroupDir) {
        Write-Host "  ! $($group.Name): no matching resources/ or content/ group, skipped"
        continue
    }

    # Build the pack contents in a scratch tree: every authored file plus the
    # .ktx for every texture that actually converted. Keeping the original is
    # load-bearing for resource-existence checks that happen before decoding.
    $scratch = Join-Path $OutputRoot ".stage-$($group.Name)"
    if (Test-Path -LiteralPath $scratch) { Remove-Item -LiteralPath $scratch -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $scratch | Out-Null

    $replaced = 0
    $kept = 0
    foreach ($file in (Get-ChildItem -LiteralPath $sourceGroupDir -File -Recurse)) {
        $relative = $file.FullName.Substring($sourceGroupDir.Length).TrimStart('\', '/')
        $destination = Join-Path $scratch $relative
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $destination) | Out-Null

        if ($textureExtensions -contains $file.Extension.ToLowerInvariant()) {
            $ktxRelative = [System.IO.Path]::ChangeExtension($relative, '.ktx')
            $ktxSource = Join-Path $astcTree $ktxRelative
            $manifestRelative = $relative.Replace('\', '/')
            if ($convertedSources.Contains($manifestRelative) -and (Test-Path -LiteralPath $ktxSource)) {
                Copy-Item -LiteralPath $ktxSource -Destination ([System.IO.Path]::ChangeExtension($destination, '.ktx')) -Force
                $replaced++
            }
            elseif ($convertedSources.Contains($manifestRelative)) {
                throw "$($group.Name): manifest lists '$manifestRelative' but the ASTC sibling is missing"
            }
            else { $kept++ }
        }
        Copy-Item -LiteralPath $file.FullName -Destination $destination -Force
    }

    # Rebuild the pack. `cmake -E tar` with an explicit file list matches how
    # cmake/Macros.cmake builds these, so entry naming stays identical.
    $zipPath = Join-Path $OutputRoot "$packDirectory\$($group.Name).zip"
    $fileList = Join-Path $scratch '.filelist.txt'
    $entries = Get-ChildItem -LiteralPath $scratch -File -Recurse |
               Where-Object { $_.Name -ne '.filelist.txt' } |
               ForEach-Object { $_.FullName.Substring($scratch.Length).TrimStart('\', '/').Replace('\', '/') }
    # WriteAllLines, not Set-Content: PowerShell 5.1's utf8 encoding emits a BOM,
    # and cmake reads it as part of the first filename.
    [System.IO.File]::WriteAllLines($fileList, [string[]]$entries)

    if (Test-Path -LiteralPath $zipPath) { Remove-Item -LiteralPath $zipPath -Force }
    Push-Location $scratch
    try {
        & $cmake -E tar c $zipPath --format=zip --files-from="$fileList" | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "cmake -E tar failed for $($group.Name)" }
    }
    finally { Pop-Location }

    Remove-Item -LiteralPath $scratch -Recurse -Force
    $totalReplaced += $replaced
    $totalKept += $kept
    Write-Host ("  {0}/{1,-14} {2,4} compressed siblings, {3,3} authored-only" -f $packDirectory, $group.Name, $replaced, $kept)
}

Write-Host ""
Write-Host "Staged $totalReplaced compressed sibling(s); $totalKept texture(s) have no compressed sibling."
Write-Host "Pass to the APK build with:  build-android.ps1 -SkipDeps -DataRoot `"$OutputRoot`""
