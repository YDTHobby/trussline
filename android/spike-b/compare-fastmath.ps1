<# Compare deterministic and fast-math trajectories within each x86 compiler. #>
[CmdletBinding()]
param(
    [int]$Steps = 2000,
    [string]$Serial = 'emulator-5554'
)

$ErrorActionPreference = 'Stop'
if ($Serial -notmatch '^emulator-') {
    throw "Refusing non-emulator serial '$Serial' while the phone is reserved."
}

$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$hostReference = Join-Path $repo 'build-solver-msvc\trussline_solver_bench.exe'
$hostFast = Join-Path $repo 'build-solver-msvc-fast\trussline_solver_bench.exe'
$androidReference = Join-Path $repo 'build-solver-seed-android-x86_64\trussline_solver_bench'
$androidFast = Join-Path $repo 'build-solver-android-fast-x86_64\trussline_solver_bench'
foreach ($path in @($hostReference, $hostFast, $androidReference, $androidFast)) {
    if (-not (Test-Path -LiteralPath $path)) { throw "Missing executable: $path" }
}

$adb = if ($env:ANDROID_HOME) { Join-Path $env:ANDROID_HOME 'platform-tools\adb.exe' } else { 'adb' }
$tempRoot = Join-Path ([IO.Path]::GetTempPath()) ("trussline-fastmath-" + [Guid]::NewGuid().ToString('N'))
[IO.Directory]::CreateDirectory($tempRoot) | Out-Null

try {
    $hostReferenceDump = Join-Path $tempRoot 'host-reference.bin'
    $hostFastDump = Join-Path $tempRoot 'host-fast.bin'
    & $hostReference --trajectory $Steps $hostReferenceDump
    if ($LASTEXITCODE -ne 0) { throw 'Host deterministic trajectory failed.' }
    & $hostFast --trajectory $Steps $hostFastDump
    if ($LASTEXITCODE -ne 0) { throw 'Host fast trajectory failed.' }
    & (Join-Path $PSScriptRoot 'compare-trajectory-dumps.ps1') `
        -Reference $hostReferenceDump -Candidate $hostFastDump `
        -Label 'MSVC deterministic vs fast-math' -ReportOnly

    $remoteReferenceExe = '/data/local/tmp/trussline_solver_reference'
    $remoteFastExe = '/data/local/tmp/trussline_solver_fast'
    $remoteReferenceDump = '/data/local/tmp/trussline-reference.bin'
    $remoteFastDump = '/data/local/tmp/trussline-fast.bin'
    & $adb -s $Serial push $androidReference $remoteReferenceExe | Out-Host
    & $adb -s $Serial push $androidFast $remoteFastExe | Out-Host
    & $adb -s $Serial shell chmod 755 $remoteReferenceExe $remoteFastExe
    & $adb -s $Serial shell $remoteReferenceExe --trajectory $Steps $remoteReferenceDump
    if ($LASTEXITCODE -ne 0) { throw 'Android deterministic trajectory failed.' }
    & $adb -s $Serial shell $remoteFastExe --trajectory $Steps $remoteFastDump
    if ($LASTEXITCODE -ne 0) { throw 'Android fast trajectory failed.' }

    $androidReferenceDump = Join-Path $tempRoot 'android-reference.bin'
    $androidFastDump = Join-Path $tempRoot 'android-fast.bin'
    & $adb -s $Serial pull $remoteReferenceDump $androidReferenceDump | Out-Host
    & $adb -s $Serial pull $remoteFastDump $androidFastDump | Out-Host
    & (Join-Path $PSScriptRoot 'compare-trajectory-dumps.ps1') `
        -Reference $androidReferenceDump -Candidate $androidFastDump `
        -Label 'Android/Clang deterministic vs fast-math' -ReportOnly
}
finally {
    if (Test-Path -LiteralPath $tempRoot) {
        Remove-Item -LiteralPath $tempRoot -Recurse -Force
    }
}
