<#
.SYNOPSIS
    Compare deterministic solver trajectories from MSVC and Android/Clang.
#>
[CmdletBinding()]
param(
    [int]$Steps = 2000,
    [double]$AbsoluteTolerance = 1e-6,
    [string]$Serial = 'emulator-5554',
    [string]$HostExecutable,
    [string]$AndroidExecutable,
    # Required acknowledgement when Serial names real hardware. This prevents
    # accidental phone use while still allowing the arm64 R-17 workflow.
    [switch]$AllowPhysicalDevice,
    # Optional TLSCENE1/2 file (V-57 exporter output). When set, both sides
    # step the real vehicle instead of the synthetic lattice.
    [string]$Scene,
    # Instances of the scene to spawn at 20 m offsets (requires -Scene).
    [int]$Actors = 1,
    # Apply the bench's built-in deterministic steering profile each substep.
    [switch]$Steer
)

$ErrorActionPreference = 'Stop'
if ($Serial -notmatch '^emulator-' -and -not $AllowPhysicalDevice) {
    throw "Serial '$Serial' is physical hardware. Re-run with -AllowPhysicalDevice."
}

$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
if (-not $HostExecutable) {
    $HostExecutable = Join-Path $repo 'build-solver-msvc\trussline_solver_bench.exe'
}
if (-not $AndroidExecutable) {
    $AndroidExecutable = Join-Path $repo 'build-solver-seed-android-x86_64\trussline_solver_bench'
}
if (-not (Test-Path -LiteralPath $HostExecutable)) { throw "Missing host executable: $HostExecutable" }
if (-not (Test-Path -LiteralPath $AndroidExecutable)) { throw "Missing Android executable: $AndroidExecutable" }

$adb = if ($env:ANDROID_HOME) { Join-Path $env:ANDROID_HOME 'platform-tools\adb.exe' } else { 'adb' }
$tempRoot = Join-Path ([IO.Path]::GetTempPath()) ("trussline-trajectory-" + [Guid]::NewGuid().ToString('N'))
[IO.Directory]::CreateDirectory($tempRoot) | Out-Null
$hostDump = Join-Path $tempRoot 'host.bin'
$androidDump = Join-Path $tempRoot 'android.bin'
$remoteExe = '/data/local/tmp/trussline_solver_bench'
$remoteDump = '/data/local/tmp/trussline-trajectory.bin'
$remoteScene = '/data/local/tmp/trussline-scene.tlscene'

$hostArgs = @('--trajectory', $Steps, $hostDump)
if ($Scene) {
    if (-not (Test-Path -LiteralPath $Scene)) { throw "Missing scene file: $Scene" }
    $hostArgs += (Resolve-Path -LiteralPath $Scene).Path
    if ($Actors -gt 1 -or $Steer) { $hostArgs += $Actors }
    if ($Steer) { $hostArgs += 'steer' }
}
elseif ($Actors -gt 1 -or $Steer) {
    throw '-Actors/-Steer require -Scene.'
}

try {
    & $HostExecutable @hostArgs
    if ($LASTEXITCODE -ne 0) { throw "Host trajectory failed: $LASTEXITCODE" }

    & $adb -s $Serial push $AndroidExecutable $remoteExe | Out-Host
    if ($LASTEXITCODE -ne 0) { throw 'ADB executable push failed.' }
    & $adb -s $Serial shell chmod 755 $remoteExe
    $remoteArgs = "--trajectory $Steps $remoteDump"
    if ($Scene) {
        & $adb -s $Serial push (Resolve-Path -LiteralPath $Scene).Path $remoteScene | Out-Host
        if ($LASTEXITCODE -ne 0) { throw 'ADB scene push failed.' }
        $remoteArgs = "$remoteArgs $remoteScene"
        if ($Actors -gt 1 -or $Steer) { $remoteArgs = "$remoteArgs $Actors" }
        if ($Steer) { $remoteArgs = "$remoteArgs steer" }
    }
    & $adb -s $Serial shell $remoteExe $remoteArgs
    if ($LASTEXITCODE -ne 0) { throw "Android trajectory failed: $LASTEXITCODE" }
    & $adb -s $Serial pull $remoteDump $androidDump | Out-Host
    if ($LASTEXITCODE -ne 0) { throw 'ADB trajectory pull failed.' }

    & (Join-Path $PSScriptRoot 'compare-trajectory-dumps.ps1') `
        -Reference $hostDump -Candidate $androidDump `
        -AbsoluteTolerance $AbsoluteTolerance -Label 'MSVC vs Android/Clang'
    if ($LASTEXITCODE -ne 0) { throw "Trajectory comparison failed: $LASTEXITCODE" }
}
finally {
    if (Test-Path -LiteralPath $tempRoot) {
        Remove-Item -LiteralPath $tempRoot -Recurse -Force
    }
}
