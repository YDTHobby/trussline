# SPDX-License-Identifier: GPL-3.0-or-later

[CmdletBinding()]
param(
    [string] $OutputDirectory
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 3.0

$astcVersion = '5.6.0'
$astcArchive = "astcenc-$astcVersion-windows-x64.zip"
$astcUrl = "https://github.com/ARM-software/astc-encoder/releases/download/$astcVersion/$astcArchive"
$astcSha256 = '25871b3f798005b11cfb2b369ee7911043d4d5e7bcde5b10cb8b51f81bf4a95d'
$etcCommit = '39422c1aa2f4889d636db5790af1d0be6ff3a226'

if (-not $OutputDirectory) {
    $OutputDirectory = Join-Path $PSScriptRoot '..\.cache\texture-tools'
}
$root = [System.IO.Path]::GetFullPath($OutputDirectory)
New-Item -ItemType Directory -Path $root -Force | Out-Null

$astcRoot = Join-Path $root "astcenc-$astcVersion"
$astcExe = Get-ChildItem -LiteralPath $astcRoot -Filter 'astcenc-sse2.exe' -File -Recurse -ErrorAction SilentlyContinue |
    Select-Object -First 1
if (-not $astcExe) {
    $archivePath = Join-Path $root $astcArchive
    Invoke-WebRequest -Uri $astcUrl -OutFile $archivePath
    $actualHash = (Get-FileHash -LiteralPath $archivePath -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($actualHash -ne $astcSha256) {
        Remove-Item -LiteralPath $archivePath -Force
        throw "ASTC encoder archive hash mismatch: expected $astcSha256, got $actualHash."
    }
    New-Item -ItemType Directory -Path $astcRoot -Force | Out-Null
    Expand-Archive -LiteralPath $archivePath -DestinationPath $astcRoot -Force
    Remove-Item -LiteralPath $archivePath -Force
    $astcExe = Get-ChildItem -LiteralPath $astcRoot -Filter 'astcenc-sse2.exe' -File -Recurse |
        Select-Object -First 1
}
if (-not $astcExe) {
    throw "ASTC encoder was not found under '$astcRoot' after extraction."
}

$etcRoot = Join-Path $root "etc2comp-$etcCommit"
$etcSource = Join-Path $etcRoot 'source'
$etcBuild = Join-Path $etcRoot 'build'
$etcExe = Get-ChildItem -LiteralPath $etcBuild -Filter 'EtcTool.exe' -File -Recurse -ErrorAction SilentlyContinue |
    Select-Object -First 1
if (-not $etcExe) {
    if (-not (Test-Path -LiteralPath (Join-Path $etcSource '.git'))) {
        New-Item -ItemType Directory -Path $etcRoot -Force | Out-Null
        git clone https://github.com/google/etc2comp.git $etcSource
        if ($LASTEXITCODE -ne 0) { throw 'git clone for etc2comp failed.' }
        git -C $etcSource checkout $etcCommit
        if ($LASTEXITCODE -ne 0) { throw "Could not check out etc2comp commit $etcCommit." }
    }
    $actualCommit = (git -C $etcSource rev-parse HEAD).Trim()
    if ($LASTEXITCODE -ne 0 -or $actualCommit -ne $etcCommit) {
        throw "Expected etc2comp commit $etcCommit, found '$actualCommit'."
    }
    cmake -S $etcSource -B $etcBuild -G 'Visual Studio 17 2022' -A x64
    if ($LASTEXITCODE -ne 0) { throw 'etc2comp CMake configure failed.' }
    cmake --build $etcBuild --config Release --target EtcTool
    if ($LASTEXITCODE -ne 0) { throw 'etc2comp build failed.' }
    $etcExe = Get-ChildItem -LiteralPath $etcBuild -Filter 'EtcTool.exe' -File -Recurse |
        Select-Object -First 1
}
if (-not $etcExe) {
    throw "EtcTool.exe was not found under '$etcBuild' after building."
}

$astcVersionOutput = (& $astcExe.FullName -version | Out-String).Trim()
if ($LASTEXITCODE -ne 0 -or $astcVersionOutput -notmatch [regex]::Escape($astcVersion)) {
    throw "Expected astcenc $astcVersion, found '$astcVersionOutput'."
}

$result = [ordered]@{
    schema = 1
    astcenc = [ordered]@{
        version = $astcVersion
        executable = $astcExe.FullName
        archive_sha256 = $astcSha256
        license = 'Apache-2.0'
    }
    etc2comp = [ordered]@{
        commit = $etcCommit
        executable = $etcExe.FullName
        license = 'Apache-2.0; bundled lodepng is Zlib'
    }
}
$result | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $root 'texture-tools.json') -Encoding utf8

Write-Host "Texture tools ready: $root"
Write-Host "astcenc: $($astcExe.FullName)"
Write-Host "EtcTool: $($etcExe.FullName)"
