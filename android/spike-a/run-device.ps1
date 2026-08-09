# Historical Spike A runner for real hardware. Physical-device use is explicit
# while the reference phone is reserved for another project.
param(
    [Parameter(Mandatory = $true)]
    [string]$Serial,
    [switch]$AllowPhysicalDevice
)

if (-not $AllowPhysicalDevice) {
    throw 'This script targets real hardware. Re-run explicitly with -AllowPhysicalDevice when the phone is available.'
}

$adb = if ($env:ANDROID_HOME) { Join-Path $env:ANDROID_HOME 'platform-tools\adb.exe' } else { 'adb' }
$spikeRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$apk = Join-Path $spikeRoot 'shell\app\build\outputs\apk\debug\app-debug.apk'
$pkg = "org.trussline.spikea"

Write-Output "=== TARGET ==="
& $adb -s $Serial shell "getprop ro.product.model; getprop ro.soc.model; getprop ro.build.version.release"

Write-Output "=== INSTALL (arm64) ==="
& $adb -s $Serial install -r -t "$apk"
Write-Output "INSTALL_EXIT=$LASTEXITCODE"

Write-Output "=== LAUNCH ==="
& $adb -s $Serial logcat -c
& $adb -s $Serial shell am start -n "$pkg/android.app.NativeActivity"
Start-Sleep -Seconds 30

Write-Output "=== LOGCAT ==="
& $adb -s $Serial logcat -d -s TrusslineSpikeA:V

Write-Output "=== CRASHES ==="
& $adb -s $Serial logcat -d -s AndroidRuntime:E DEBUG:F libc:F CRASH:E

Write-Output "=== ALIVE? ==="
$p = & $adb -s $Serial shell "pidof $pkg"
if ("$p".Trim()) { Write-Output "ALIVE pid=$($p.Trim())" } else { Write-Output "NOT RUNNING" }

Write-Output "=== VULKAN DEVICE (from Ogre.log) ==="
& $adb -s $Serial shell "run-as $pkg cat files/Ogre.log" 2>$null | Select-String -Pattern "Vulkan|Vendor ID|Device ID|API Version|Driver" | Select-Object -First 10

Write-Output "=== SCREENSHOT ==="
& $adb -s $Serial shell screencap -p /sdcard/spikea_device.png
& $adb -s $Serial pull /sdcard/spikea_device.png (Join-Path $spikeRoot 'spikea-device.png')
