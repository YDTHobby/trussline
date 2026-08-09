[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$Serial,

    [ValidateRange(5, 1800)]
    [int]$DurationSeconds = 30,

    [string]$OutputRoot,

    [switch]$ShowOverlay
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
if ([string]::IsNullOrWhiteSpace($OutputRoot)) {
    $OutputRoot = Join-Path $repoRoot 'docs\evidence\performance'
}

$adb = (Get-Command adb -ErrorAction Stop).Source
$deviceState = (& $adb -s $Serial get-state 2>&1 | Out-String).Trim()
if ($LASTEXITCODE -ne 0 -or $deviceState -ne 'device') {
    throw "ADB device '$Serial' is not online and authorized."
}

$isEmulator = (& $adb -s $Serial shell getprop ro.kernel.qemu | Out-String).Trim()
if ($isEmulator -eq '1') {
    throw 'Performance evidence must come from physical hardware (D-013), not an emulator.'
}

$appPid = (& $adb -s $Serial shell pidof org.trussline.game | Out-String).Trim()
if ([string]::IsNullOrWhiteSpace($appPid)) {
    throw 'Trussline is not running. Launch a representative terrain/vehicle preset first.'
}
$surfaceFlingerPid = (& $adb -s $Serial shell pidof surfaceflinger | Out-String).Trim()
if ([string]::IsNullOrWhiteSpace($surfaceFlingerPid)) {
    throw 'SurfaceFlinger PID is unavailable; frame-timeline ownership could not be recorded.'
}

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$outputDir = Join-Path $OutputRoot $stamp
New-Item -ItemType Directory -Path $outputDir -Force | Out-Null

$remoteTrace = "/data/misc/perfetto-traces/trussline-$stamp.perfetto-trace"
$localTrace = Join-Path $outputDir "trussline-$stamp.perfetto-trace"
$overlayEnabledByScript = $false
$tracePulled = $false

try {
    (& $adb -s $Serial shell getprop) | Set-Content -Encoding utf8 (Join-Path $outputDir 'device-properties.txt')
    (& $adb -s $Serial shell ps -T -p $appPid) | Set-Content -Encoding utf8 (Join-Path $outputDir 'threads-before.txt')
    (& $adb -s $Serial shell dumpsys thermalservice) | Set-Content -Encoding utf8 (Join-Path $outputDir 'thermal-before.txt')
    (& $adb -s $Serial shell dumpsys SurfaceFlinger --display-id) | Set-Content -Encoding utf8 (Join-Path $outputDir 'displays.txt')

    & $adb -s $Serial logcat -c
    if ($LASTEXITCODE -ne 0) {
        throw 'Could not clear logcat before the bounded capture.'
    }

    if ($ShowOverlay) {
        & $adb -s $Serial shell input keyevent KEYCODE_F
        if ($LASTEXITCODE -ne 0) {
            throw 'Could not toggle the in-game frame-time overlay.'
        }
        $overlayEnabledByScript = $true
    }

    Write-Host "Capturing $DurationSeconds seconds from PID $appPid on $Serial..."
    # Perfetto light mode is intentionally used here: it is supported by the
    # Android shell tool across the project's API range and captures scheduler,
    # frequency/idle, SurfaceFlinger, graphics, input, power, and thermal tracks.
    & $adb -s $Serial shell perfetto `
        -o $remoteTrace `
        -t "${DurationSeconds}s" `
        -b 64mb `
        -a org.trussline.game `
        sched freq idle gfx view wm am ss input power thermal
    if ($LASTEXITCODE -ne 0) {
        throw 'Perfetto capture failed; no performance result may be inferred.'
    }

    & $adb -s $Serial pull $remoteTrace $localTrace
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path $localTrace)) {
        throw 'Perfetto completed but the trace could not be pulled.'
    }
    $tracePulled = $true

    (& $adb -s $Serial logcat -d -v threadtime -s `
        'Trussline/Swappy:I' 'Trussline/SwappyStats:I' 'Trussline/SwappyTiming:I' `
        'FrameStatistics:I' '*:S') |
        Set-Content -Encoding utf8 (Join-Path $outputDir 'swappy.logcat.txt')
    (& $adb -s $Serial logcat -d -v threadtime -s `
        'Trussline:V' 'Trussline/stdio:V' 'AndroidRuntime:E' 'DEBUG:V' '*:S') |
        Set-Content -Encoding utf8 (Join-Path $outputDir 'session.logcat.txt')
    (& $adb -s $Serial shell dumpsys gfxinfo org.trussline.game framestats) |
        Set-Content -Encoding utf8 (Join-Path $outputDir 'gfxinfo-framestats.txt')
    (& $adb -s $Serial shell ps -T -p $appPid) |
        Set-Content -Encoding utf8 (Join-Path $outputDir 'threads-after.txt')
    (& $adb -s $Serial shell dumpsys thermalservice) |
        Set-Content -Encoding utf8 (Join-Path $outputDir 'thermal-after.txt')

    $traceHash = (Get-FileHash -Algorithm SHA256 $localTrace).Hash.ToLowerInvariant()
    $appPidAfter = (& $adb -s $Serial shell pidof org.trussline.game | Out-String).Trim()
    $surfaceFlingerPidAfter = (& $adb -s $Serial shell pidof surfaceflinger | Out-String).Trim()
    $metadata = [ordered]@{
        captured_at_local = (Get-Date).ToString('o')
        serial = $Serial
        package = 'org.trussline.game'
        pid_at_start = [int]$appPid
        pid_at_end = $appPidAfter
        same_pid_survived = ($appPidAfter -eq $appPid)
        surfaceflinger_pid_at_start = [int]$surfaceFlingerPid
        surfaceflinger_pid_at_end = $surfaceFlingerPidAfter
        same_surfaceflinger_pid_survived = ($surfaceFlingerPidAfter -eq $surfaceFlingerPid)
        duration_seconds = $DurationSeconds
        trace_file = (Split-Path -Leaf $localTrace)
        trace_sha256 = $traceHash
        overlay_requested = [bool]$ShowOverlay
        interpretation = 'Capture artifact only; classify it with the scenario-specific workload and human observations.'
    }
    $metadata | ConvertTo-Json | Set-Content -Encoding utf8 (Join-Path $outputDir 'metadata.json')

    $summarySql = Join-Path $PSScriptRoot 'performance-summary.sql'
    if (Test-Path $summarySql) {
        Copy-Item -LiteralPath $summarySql -Destination (Join-Path $outputDir 'performance-summary.sql')
    }

    @(
        '# Trussline performance capture'
        ''
        "- Device serial: $Serial"
        "- PID at start: $appPid"
        "- SurfaceFlinger PID at start: $surfaceFlingerPid"
        "- Duration: $DurationSeconds seconds"
        "- Trace: $(Split-Path -Leaf $localTrace)"
        "- SHA-256: $traceHash"
        '- Open the trace in https://ui.perfetto.dev.'
        '- Inspect `TrussPhysics` CPU residency, CPU frequency/idle, SurfaceFlinger frame timeline, and thermal tracks.'
        '- Run the copied `performance-summary.sql` with the official Perfetto trace processor; verify its surface-layer inventory and recorded SurfaceFlinger PID before accepting the NULL-layer frame filter.'
        '- Compare `swappy.logcat.txt` histograms with the in-game 33.33 ms frame-time line.'
        '- `session.logcat.txt` records the manual-to-scripted transition and any native/Java fault.'
        '- The capture alone is not a thermal, audio, lifecycle, or control-feel verdict; record the scenario and human observations separately.'
    ) | Set-Content -Encoding utf8 (Join-Path $outputDir 'README.md')

    Write-Host "Capture complete: $outputDir"
}
finally {
    if ($overlayEnabledByScript) {
        & $adb -s $Serial shell input keyevent KEYCODE_F | Out-Null
    }
    if ($tracePulled) {
        & $adb -s $Serial shell rm -f -- $remoteTrace | Out-Null
    }
}
