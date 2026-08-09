<#
.SYNOPSIS
    Builds Trussline for Android arm64-v8a: dependencies, then the APK.

.DESCRIPTION
    One command, from a clean checkout to an installable APK. This exists
    because the build has a lot of moving parts that are easy to get subtly
    wrong - and several of the mistakes produce an APK that builds, installs,
    and then dies on launch. Encoding the working invocation here is cheaper
    than rediscovering it, and it is what Phase 2.4's CI job will run.

    Steps:
      1. Superbuild - every third-party dependency, cross-compiled for arm64.
         Slow the first time (OGRE alone is substantial), cached afterwards.
      2. Gradle assembleDebug - the game plus the APK.

.PARAMETER SkipDeps
    Skip the superbuild. Use when only game code changed.

.PARAMETER Release
    Build the release variant instead of debug. Note it is still signed with
    the debug key - real signing is Phase 9.

.PARAMETER Abi
    arm64-v8a (default, the only shipping ABI per D-003) or x86_64 (emulator
    only - never release evidence, see D-013).

.PARAMETER DataRoot
    Built game-data root containing resources/, content/, and languages/. When
    present it is packaged into the APK for versioned first-run extraction.

.PARAMETER SkipBundledContent
    Build an assetless developer APK. The manifest remains present with
    version=none, and deploy-android.ps1 can still stage data with run-as.

.EXAMPLE
    .\build-android.ps1
    .\build-android.ps1 -SkipDeps
    .\build-android.ps1 -Abi x86_64
#>
[CmdletBinding()]
param(
    [switch]$SkipDeps,
    [switch]$Release,
    [string]$DataRoot,
    [switch]$SkipBundledContent,
    [ValidateSet('arm64-v8a','x86_64')]
    [string]$Abi = 'arm64-v8a'
)

$ErrorActionPreference = 'Stop'

$AndroidDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RepoRoot   = Split-Path -Parent $AndroidDir

# The build directory is ABI-scoped, and must stay that way. A single shared
# 'build' dir looks fine - each configure just overwrites the last - but the
# result is that whichever ABI ran most recently silently owns out/, so an
# x86_64 APK links against arm64 archives (or vice versa) and the failure
# surfaces much later as a baffling link or load error. Building the other ABI
# also invalidates nothing visible, so the stale tree looks freshly built.
$DepsBuild  = Join-Path $AndroidDir "superbuild\build-$Abi"
$DepsOut    = Join-Path $DepsBuild 'out'

function Fail($msg) { Write-Host "`nERROR: $msg" -ForegroundColor Red; exit 1 }
function Step($msg) { Write-Host "`n=== $msg ===" -ForegroundColor Cyan }

# --- Toolchain discovery ----------------------------------------------------
#
# JAVA_HOME is checked explicitly because the failure mode is confusing: a JRE 8
# on PATH gives Gradle an "Unsupported class file major version" error that
# reads like a Gradle bug rather than a JDK version problem. This machine has
# had exactly that happen more than once.

$ndkRoot = $env:ANDROID_NDK_HOME
if (-not $ndkRoot) {
    $sdk = if ($env:ANDROID_HOME) { $env:ANDROID_HOME } else { "$env:LOCALAPPDATA\Android\Sdk" }
    $ndkRoot = Get-ChildItem (Join-Path $sdk 'ndk') -Directory -ErrorAction SilentlyContinue |
               Sort-Object Name -Descending | Select-Object -First 1 -ExpandProperty FullName
}
if (-not $ndkRoot -or -not (Test-Path $ndkRoot)) {
    Fail "NDK not found. Set ANDROID_NDK_HOME, or install it via the SDK manager."
}

$jdk = $env:JAVA_HOME
if (-not $jdk -or -not (Test-Path (Join-Path $jdk 'bin\javac.exe'))) {
    $jdk = Get-ChildItem 'C:\Program Files\Eclipse Adoptium' -Directory -ErrorAction SilentlyContinue |
           Where-Object { $_.Name -match '^jdk-(1[7-9]|2\d)' } |
           Sort-Object Name -Descending | Select-Object -First 1 -ExpandProperty FullName
}
if (-not $jdk) { Fail "No JDK 17+ found. Gradle 8 will not run on a JRE, and not on Java 8." }
$env:JAVA_HOME = $jdk

$gradle = Get-Command gradle -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source
if (-not $gradle) {
    # Reuse a wrapper distribution if one has been downloaded before. Saves
    # pulling ~130 MB just to build.
    $gradle = Get-ChildItem "$env:USERPROFILE\.gradle\wrapper\dists" -Recurse -Filter 'gradle.bat' -ErrorAction SilentlyContinue |
              Where-Object { $_.FullName -match 'gradle-8\.' } |
              Sort-Object FullName -Descending | Select-Object -First 1 -ExpandProperty FullName
}
if (-not $gradle) { Fail "Gradle not found. Install it, or run once from Android Studio to fetch a wrapper." }

Write-Host "NDK    : $ndkRoot"
Write-Host "JDK    : $jdk"
Write-Host "Gradle : $gradle"

# --- 1. Dependencies --------------------------------------------------------

if (-not $SkipDeps) {
    Step "Building dependencies for $Abi (slow on a cold cache)"
    & cmake -S (Join-Path $AndroidDir 'superbuild') -B $DepsBuild -G Ninja `
            "-DANDROID_NDK=$ndkRoot" "-DTL_ANDROID_ABI=$Abi" -DCMAKE_BUILD_TYPE=Release
    if ($LASTEXITCODE -ne 0) { Fail "Dependency configure failed." }

    & cmake --build $DepsBuild
    if ($LASTEXITCODE -ne 0) { Fail "Dependency build failed." }
} else {
    Step "Skipping dependencies (-SkipDeps)"
}

if (-not (Test-Path (Join-Path $DepsOut 'lib'))) {
    Fail "No dependencies at $DepsOut. Run without -SkipDeps first."
}

# --- 2. APK -----------------------------------------------------------------

Step "Building the APK"

# local.properties is machine-specific and gitignored, so generate it rather
# than expecting it to be there on a fresh clone.
$appDir = Join-Path $AndroidDir 'app'
$sdkDir = if ($env:ANDROID_HOME) { $env:ANDROID_HOME } else { "$env:LOCALAPPDATA\Android\Sdk" }
Set-Content -Path (Join-Path $appDir 'local.properties') -Encoding ascii -Value @(
    '# Generated by build-android.ps1. Machine-specific; not committed.'
    "sdk.dir=$($sdkDir -replace '\\','\\')"
)

$task = if ($Release) { 'assembleRelease' } else { 'assembleDebug' }
$gradleArgs = @('-p', $appDir, "-PtrusslineDeps=$DepsOut", "-PtrusslineAbi=$Abi")
if (-not $SkipBundledContent) {
    if (-not $DataRoot) {
        foreach ($candidate in @("$RepoRoot\build-ogre14\bin", "$RepoRoot\redist")) {
            if (Test-Path (Join-Path $candidate 'resources\skeleton.zip')) {
                $DataRoot = $candidate
                break
            }
        }
    }
    if ($DataRoot) {
        $DataRoot = (Resolve-Path $DataRoot).Path
        $gradleArgs += "-PtrusslineDataRoot=$DataRoot"
        Write-Host "Data   : $DataRoot (bundled for first-run extraction)"
    } else {
        Write-Host 'Data   : none found; building an assetless developer APK' -ForegroundColor DarkYellow
    }
} else {
    Write-Host 'Data   : skipped (-SkipBundledContent)' -ForegroundColor DarkYellow
}

& $gradle @gradleArgs $task --no-daemon
if ($LASTEXITCODE -ne 0) { Fail "APK build failed." }

# --- 3. Verify the artifact -------------------------------------------------
#
# Not optional. Every Android defect found so far produced a build that
# "succeeded" - a missing entry point, stripped JNI symbols, a library named
# libRoR_d.so that the manifest does not reference. Checking the artifact is
# the only way to catch those without a device.

Step "Verifying the APK"

$apk = Get-ChildItem $appDir -Recurse -Filter '*.apk' | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $apk) { Fail "No APK produced." }
Write-Host ("APK      : {0} ({1:N1} MB)" -f $apk.Name, ($apk.Length / 1MB))

$jar = Join-Path $jdk 'bin\jar.exe'
$apkEntries = @(& $jar tf $apk.FullName)
if ($LASTEXITCODE -ne 0 -or $apkEntries -notcontains 'assets/trussline-data/content-manifest.properties') {
    Fail 'APK is missing the bundled-data manifest; first-run extraction cannot determine content state.'
}
if ($DataRoot -and $apkEntries -notcontains 'assets/trussline-data/resources/skeleton.zip') {
    Fail 'A data root was supplied, but resources/skeleton.zip is absent from the APK.'
}

$so = Get-ChildItem (Join-Path $appDir 'app\build') -Recurse -Filter 'libRoR.so' |
      Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $so) { Fail "libRoR.so not found. The manifest's android.app.lib_name expects exactly this name." }

$nm = Get-ChildItem (Join-Path $ndkRoot 'toolchains\llvm\prebuilt') -Recurse -Filter 'llvm-nm.exe' | Select-Object -First 1
if ($nm) {
    $syms = & $nm.FullName -D --defined-only $so.FullName 2>$null
    $hasMain = ($syms | Select-String -Pattern 'T android_main').Count -gt 0
    $jniCount = ($syms | Select-String -Pattern 'GameActivity').Count

    Write-Host ("android_main : {0}" -f $(if ($hasMain) { 'exported' } else { 'MISSING' }))
    Write-Host ("GameActivity : {0} symbols" -f $jniCount)

    if (-not $hasMain) {
        Fail "android_main is not exported - GameActivity was not found at configure time, so the APK has no entry point."
    }
    if ($jniCount -lt 10) {
        Fail "GameActivity JNI symbols were stripped. The archive needs --whole-archive; without it the app dies at startup with UnsatisfiedLinkError."
    }
}

Write-Host "`nOK. Install with: adb install -r `"$($apk.FullName)`"" -ForegroundColor Green
