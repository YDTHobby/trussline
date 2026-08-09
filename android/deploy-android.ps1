<#
.SYNOPSIS
    Installs the Trussline APK on a connected device/emulator and delivers game
    content to it.

.DESCRIPTION
    Developer override for Phase 3.1. Normal builds package game data in the
    APK and TrusslineActivity extracts it transactionally on first run. This
    script can still replace internal files with `run-as` for quick iteration
    without rebuilding the large asset bundle.

    IMPORTANT: the source is the *built* data layout, not the repository's
    resources/ directory. The build packs each resource directory into a .zip
    and OGRE reads the archives; pushing the loose source tree produces a
    FileNotFoundException for resources/skeleton.zip, which looks like missing
    content rather than the wrong layout.

    None of this override is a shipping mechanism. It intentionally bypasses
    the bundle version marker and is limited to debuggable builds.

.PARAMETER SkipContent
    Install the APK only. Content changes rarely; the APK changes constantly.

.PARAMETER SkipApk
    Push content only.

.PARAMETER Launch
    Start the activity after installing, and tail logcat.

.PARAMETER DataRoot
    Where the built data lives. Defaults to the desktop reference build's output,
    then redist/. Depending on a desktop build for Android content is not
    elegant; it is, however, honest about what this stage is.

.PARAMETER Serial
    Target a specific device (`adb devices` serial). With an emulator and a
    phone both attached, adb refuses to act at all, so this picks one.

.PARAMETER Config
    Optional RoR.cfg preset to install into the app's internal `files/config`
    directory through `run-as`. A successful push to `/sdcard/Android/data`
    does not mean the app will read that file on Android 11+.

.PARAMETER Emulator
    Target the emulator instead of the physical device. Physical hardware wins
    by default: it is the only source of valid evidence (D-013), and silently
    testing on an emulator when a phone is plugged in is the more dangerous
    mistake of the two.

.EXAMPLE
    .\deploy-android.ps1 -Launch
    .\deploy-android.ps1 -SkipContent -Launch
    .\deploy-android.ps1 -Emulator -Launch
#>
[CmdletBinding()]
param(
    [switch]$SkipContent,
    [switch]$SkipApk,
    [switch]$Launch,
    [string]$DataRoot,
    [string]$Serial,
    [string]$Config,
    [switch]$Emulator
)

# Deliberately NOT 'Stop'.
#
# adb writes its progress and summary lines ("43 files pushed... 31.5 MB/s") to
# stderr, not stdout. Windows PowerShell wraps a native command's stderr in
# ErrorRecords whenever its output is piped, and under ErrorActionPreference =
# 'Stop' that turns a perfectly successful push into a terminating
# NativeCommandError. Exit codes are checked explicitly below instead, which is
# what actually indicates failure.
$ErrorActionPreference = 'Continue'

$AndroidDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RepoRoot   = Split-Path -Parent $AndroidDir
$Package    = 'org.trussline.game'
$Activity   = 'org.trussline.game.TrusslineActivity'

# Staging area for content on its way into app-internal storage. adb can write
# here freely; Android/data it cannot. See the content section below.
$StageDir   = "/data/local/tmp/trussline-data"

function Fail($msg) { Write-Host "`nERROR: $msg" -ForegroundColor Red; exit 1 }
function Step($msg) { Write-Host "`n=== $msg ===" -ForegroundColor Cyan }

$adb = Get-Command adb -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source
if (-not $adb) {
    $sdk = if ($env:ANDROID_HOME) { $env:ANDROID_HOME } else { "$env:LOCALAPPDATA\Android\Sdk" }
    $candidate = Join-Path $sdk 'platform-tools\adb.exe'
    if (Test-Path $candidate) { $adb = $candidate }
}
if (-not $adb) { Fail "adb not found. Install platform-tools, or put adb on PATH." }

# Device selection.
#
# adb refuses to do anything when several devices are attached, and both a phone
# and an emulator being connected at once is the normal state here. Physical
# hardware is chosen by default because it is the only source of evidence that
# counts (D-013) - quietly testing the emulator while a phone sits plugged in is
# the worse of the two possible mistakes.
$devices = @(& $adb devices | Select-Object -Skip 1 | Where-Object { $_ -match '\sdevice$' } |
             ForEach-Object { ($_ -split '\s+')[0] })

if (-not $devices) { Fail "No device or emulator connected. See BUILDING-ANDROID.md section 6." }

if (-not $Serial) {
    $physical = @($devices | Where-Object { $_ -notlike 'emulator-*' })
    $emulated = @($devices | Where-Object { $_ -like 'emulator-*' })

    if ($Emulator) {
        if (-not $emulated) { Fail "-Emulator given, but no emulator is attached." }
        $Serial = $emulated[0]
    }
    elseif ($physical) {
        $Serial = $physical[0]
        if ($emulated) {
            Write-Host "Note   : emulator also attached; using the physical device. -Emulator overrides." -ForegroundColor DarkYellow
        }
    }
    else {
        $Serial = $emulated[0]
        Write-Host "Note   : emulator only - results are NOT Gate 1 evidence (D-013)." -ForegroundColor DarkYellow
    }
}

if ($devices -notcontains $Serial) {
    Fail "Device '$Serial' is not attached. Available: $($devices -join ', ')"
}

# Every adb call goes through this so the target cannot drift mid-script.
$adbArgs = @('-s', $Serial)

$model = (& $adb @adbArgs shell getprop ro.product.model).Trim()
$abi   = (& $adb @adbArgs shell getprop ro.product.cpu.abi).Trim()
Write-Host "Device : $Serial  ($model, $abi)"

if (-not $SkipApk) {
    Step "Installing the APK"
    $apk = Get-ChildItem (Join-Path $AndroidDir 'app') -Recurse -Filter '*.apk' |
           Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $apk) { Fail "No APK found. Run build-android.ps1 first." }

    Write-Host ("APK    : {0} ({1:N1} MB)" -f $apk.Name, ($apk.Length / 1MB))
    & $adb @adbArgs install -r $apk.FullName
    if ($LASTEXITCODE -ne 0) { Fail "adb install failed." }
}

if (-not $SkipContent) {
    Step "Pushing game data"

    if (-not $DataRoot) {
        foreach ($candidate in @("$RepoRoot\build-ogre14\bin", "$RepoRoot\redist")) {
            if (Test-Path (Join-Path $candidate 'resources\skeleton.zip')) { $DataRoot = $candidate; break }
        }
    }
    if (-not $DataRoot) {
        Fail ("No built game data found. Expected resources/skeleton.zip under " +
              "build-ogre14/bin or redist. Build the desktop reference first, or " +
              "pass -DataRoot. NOTE: the repository's own resources/ directory is " +
              "NOT what to push - it holds the loose sources the build packs into " +
              ".zip archives, and the game reads the archives.")
    }
    Write-Host "Data   : $DataRoot"

    # Two-stage delivery: push to /data/local/tmp, then copy into the app's
    # INTERNAL storage with run-as.
    #
    # The direct route - pushing to the external files directory - works on an
    # emulator and fails on real Android 11+ hardware, which is the worst
    # possible combination because it looks solved until it is tested properly:
    #
    #   * `adb push` cannot create directories under Android/data
    #     ("remote secure_mkdirs() failed: Operation not permitted");
    #   * directories made with `adb shell mkdir` are owned by `shell`, mode
    #     0770, so the app cannot read what was pushed into them - the game
    #     reports FileNotFoundException for files that are plainly there;
    #   * `run-as` cannot repair that either: it does not get the app's FUSE
    #     view of external storage and cannot traverse /sdcard/Android at all.
    #
    # /data/local/tmp is freely writable by adb, and `run-as` runs as the app's
    # own uid, so everything it copies is app-owned by construction. Costs a
    # temporary second copy on the device; the staging area is removed after.
    $srcDirs = @('resources', 'content', 'languages') | Where-Object { Test-Path (Join-Path $DataRoot $_) }
    if (-not $srcDirs) { Fail "No resources/content/languages directories under $DataRoot." }

    & $adb @adbArgs shell "rm -rf $StageDir; mkdir -p $StageDir" | Out-Null

    foreach ($dir in $srcDirs) {
        Write-Host "  staging $dir ..."
        & $adb @adbArgs push "$(Join-Path $DataRoot $dir)" "$StageDir/$dir"
        if ($LASTEXITCODE -ne 0) { Fail "Push of $dir to the staging area failed." }
    }

    Write-Host "  installing into app storage ..."
    # Replace wholesale rather than merging - a previously delivered layout
    # left in place mixes with the new one and is far harder to diagnose than
    # an empty directory.
    $rmList  = ($srcDirs | ForEach-Object { "files/$_" }) -join ' '
    $cpList  = ($srcDirs | ForEach-Object { "$StageDir/$_" }) -join ' '
    & $adb @adbArgs shell "run-as $Package sh -c 'rm -rf $rmList && cp -r $cpList files/'"
    if ($LASTEXITCODE -ne 0) { Fail "run-as copy into app storage failed. Is this a debuggable build?" }

    & $adb @adbArgs shell "rm -rf $StageDir" | Out-Null

    # Verify from the app's own point of view, not the shell's. The shell can
    # see files the app cannot, which is precisely the failure this replaced.
    $probe = & $adb @adbArgs shell "run-as $Package sh -c 'ls files/resources/skeleton.zip 2>/dev/null || echo MISSING'"
    if ("$probe".Trim() -like '*MISSING*') {
        Fail "Content is not readable by the app after delivery."
    }
    Write-Host "  verified readable by the app" -ForegroundColor Green
}

if ($Config) {
    Step "Installing test configuration"
    $resolvedConfig = Resolve-Path -LiteralPath $Config -ErrorAction SilentlyContinue
    if (-not $resolvedConfig) { Fail "Config file not found: $Config" }

    $configStage = "/data/local/tmp/trussline-RoR.cfg"
    & $adb @adbArgs push $resolvedConfig.Path $configStage
    if ($LASTEXITCODE -ne 0) { Fail "Config staging push failed." }

    & $adb @adbArgs shell "run-as $Package sh -c 'mkdir -p files/config && cp $configStage files/config/RoR.cfg'"
    if ($LASTEXITCODE -ne 0) { Fail "Config copy into app storage failed. Is this a debuggable build?" }

    $remoteBytes = (& $adb @adbArgs shell "run-as $Package sh -c 'wc -c < files/config/RoR.cfg'").Trim()
    $localBytes = (Get-Item -LiteralPath $resolvedConfig.Path).Length
    if ($remoteBytes -ne "$localBytes") {
        Fail "Config verification failed: local=$localBytes bytes, device=$remoteBytes bytes."
    }

    & $adb @adbArgs shell "rm -f $configStage" | Out-Null
    Write-Host "Config : $($resolvedConfig.Path) ($localBytes bytes, verified)" -ForegroundColor Green
}

if ($Launch) {
    Step "Launching"
    & $adb @adbArgs shell am force-stop $Package | Out-Null
    & $adb @adbArgs logcat -c
    & $adb @adbArgs shell am start -W -n "$Package/$Activity"
    if ($LASTEXITCODE -ne 0) { Fail "Activity failed to start." }

    Write-Host "`nTailing logcat (Ctrl-C to stop)...`n" -ForegroundColor Cyan
    # Trussline covers our own logging and the stdout/stderr bridge; AndroidRuntime
    # catches Java-side death, which is where the least obvious failures land.
    & $adb @adbArgs logcat -s Trussline:V Trussline/stdio:V AndroidRuntime:E DEBUG:V
}
