# SPDX-License-Identifier: GPL-3.0-or-later

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string] $InputPath,

    [Parameter(Mandatory = $true)]
    [string] $OutputDirectory,

    [string] $OgreToolsDirectory,

    [string] $ExpectedOgreVersion = '14.5.2'
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 3.0

function Find-OgreToolDirectory {
    param([string] $ExplicitDirectory)

    $candidateDirectories = [System.Collections.Generic.List[string]]::new()
    if ($ExplicitDirectory) {
        $candidateDirectories.Add($ExplicitDirectory)
    }
    if ($env:TRUSSLINE_OGRE_TOOLS) {
        $candidateDirectories.Add($env:TRUSSLINE_OGRE_TOOLS)
    }

    foreach ($toolName in @('OgreMeshUpgrader.exe', 'OgreMeshUpgrader')) {
        $command = Get-Command $toolName -ErrorAction SilentlyContinue
        if ($command) {
            $candidateDirectories.Add((Split-Path -Parent $command.Source))
        }
    }

    $conanBuildRoot = Join-Path $env:USERPROFILE '.conan2\p\b'
    if (Test-Path -LiteralPath $conanBuildRoot) {
        Get-ChildItem -LiteralPath $conanBuildRoot -Filter OgreMeshUpgrader.exe -File -Recurse |
            ForEach-Object { $candidateDirectories.Add($_.DirectoryName) }
    }

    foreach ($candidate in $candidateDirectories) {
        $directory = [System.IO.Path]::GetFullPath($candidate)
        $upgrader = Join-Path $directory 'OgreMeshUpgrader.exe'
        $converter = Join-Path $directory 'OgreXMLConverter.exe'
        if ((Test-Path -LiteralPath $upgrader -PathType Leaf) -and
            (Test-Path -LiteralPath $converter -PathType Leaf)) {
            return $directory
        }
    }

    throw 'Could not find OgreMeshUpgrader.exe and OgreXMLConverter.exe. Pass -OgreToolsDirectory or set TRUSSLINE_OGRE_TOOLS to the pinned OGRE 14.5.2 host tools directory.'
}

function Invoke-OgreTool {
    param(
        [string] $Executable,
        [string[]] $Arguments
    )

    & $Executable @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "$(Split-Path -Leaf $Executable) exited with code $LASTEXITCODE."
    }
}

$source = Get-Item -LiteralPath $InputPath
$sourceRoot = if ($source.PSIsContainer) { $source.FullName } else { $source.DirectoryName }
$outputRoot = [System.IO.Path]::GetFullPath($OutputDirectory)
$sourcePrefix = $sourceRoot.TrimEnd([System.IO.Path]::DirectorySeparatorChar) + [System.IO.Path]::DirectorySeparatorChar
$outputPrefix = $outputRoot.TrimEnd([System.IO.Path]::DirectorySeparatorChar) + [System.IO.Path]::DirectorySeparatorChar
if ($outputRoot -eq $sourceRoot -or $outputPrefix.StartsWith($sourcePrefix, [System.StringComparison]::OrdinalIgnoreCase)) {
    throw 'OutputDirectory must be outside InputPath so generated files cannot be consumed as inputs on the next run.'
}

$assets = @(if ($source.PSIsContainer) {
    Get-ChildItem -LiteralPath $source.FullName -File -Recurse |
        Where-Object { $_.Extension -in @('.mesh', '.skeleton') } |
        Sort-Object FullName
} elseif ($source.Extension -in @('.mesh', '.skeleton')) {
    $source
} else {
    throw "Unsupported input '$($source.FullName)'; expected a .mesh or .skeleton file, or a directory containing them."
})

if ($assets.Count -eq 0) {
    throw "No .mesh or .skeleton files found under '$($source.FullName)'."
}

$tools = Find-OgreToolDirectory $OgreToolsDirectory
$meshUpgrader = Join-Path $tools 'OgreMeshUpgrader.exe'
$xmlConverter = Join-Path $tools 'OgreXMLConverter.exe'
$toolVersion = (& $meshUpgrader -v | Out-String).Trim()
if ($LASTEXITCODE -ne 0 -or $toolVersion -notmatch [regex]::Escape($ExpectedOgreVersion)) {
    throw "Expected OGRE $ExpectedOgreVersion tools, found '$toolVersion' in '$tools'."
}

New-Item -ItemType Directory -Path $outputRoot -Force | Out-Null
$workRoot = Join-Path ([System.IO.Path]::GetTempPath()) ('trussline-ogre-reencode-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $workRoot | Out-Null

$manifestEntries = [System.Collections.Generic.List[object]]::new()
try {
    foreach ($asset in $assets) {
        $relativePath = if ($source.PSIsContainer) {
            $asset.FullName.Substring($sourcePrefix.Length)
        } else {
            $asset.Name
        }
        $destination = Join-Path $outputRoot $relativePath
        $destinationDirectory = Split-Path -Parent $destination
        New-Item -ItemType Directory -Path $destinationDirectory -Force | Out-Null

        $stagedOutput = Join-Path $workRoot ([guid]::NewGuid().ToString('N') + $asset.Extension)
        $logPath = Join-Path $workRoot ([guid]::NewGuid().ToString('N') + '.log')
        if ($asset.Extension -eq '.mesh') {
            Invoke-OgreTool $meshUpgrader @('-log', $logPath, $asset.FullName, $stagedOutput)
            $pipeline = 'OgreMeshUpgrader latest'
        } else {
            $xmlPath = Join-Path $workRoot ([guid]::NewGuid().ToString('N') + '.skeleton.xml')
            Invoke-OgreTool $xmlConverter @('-q', '-log', $logPath, $asset.FullName, $xmlPath)
            Invoke-OgreTool $xmlConverter @('-q', '-log', $logPath, $xmlPath, $stagedOutput)
            $pipeline = 'OgreXMLConverter binary-to-XML-to-latest'
        }

        Move-Item -LiteralPath $stagedOutput -Destination $destination -Force
        $manifestEntries.Add([ordered]@{
            path = $relativePath.Replace('\', '/')
            kind = $asset.Extension.TrimStart('.')
            pipeline = $pipeline
            source_sha256 = (Get-FileHash -LiteralPath $asset.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
            output_sha256 = (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash.ToLowerInvariant()
            output_bytes = (Get-Item -LiteralPath $destination).Length
        })
    }
} finally {
    if (Test-Path -LiteralPath $workRoot) {
        Remove-Item -LiteralPath $workRoot -Recurse -Force
    }
}

$manifest = [ordered]@{
    schema = 1
    ogre_tools = $toolVersion
    source = $source.Name
    assets = $manifestEntries
}
$manifestPath = Join-Path $outputRoot 'reencode-manifest.json'
$manifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $manifestPath -Encoding utf8

Write-Host "Re-encoded $($manifestEntries.Count) OGRE asset(s) with $toolVersion."
Write-Host "Output: $outputRoot"
Write-Host "Manifest: $manifestPath"
