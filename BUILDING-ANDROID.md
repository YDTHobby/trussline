# Building Trussline for Android

Target: **arm64-v8a, Vulkan, Android 8.0+ (API 26+)**. No 32-bit, no GLES, no x86 except an optional emulator build for iteration (D-003).

> The build must be reproducible from this document alone. If you had to figure something out that isn't written here, that's a documentation bug — fix it while you remember.

## 1. Prerequisites

| Tool | Version | Notes |
|---|---|---|
| Android Studio | latest stable | Optional for building, but you want it for the profilers and device manager |
| Android SDK Platform | API 34+ | Compile SDK; min SDK stays at 26 |
| Android NDK | **`27.3.13750724`** (r27 LTS, latest patch) | Installed via `sdkmanager --install "ndk;27.3.13750724"`. Pinned in D-014; the CI workflow's r-name must be confirmed to match |
| CMake | 3.24+ | The NDK ships one; a system CMake also works |
| Ninja | any recent | Much faster than Make for the superbuild |
| JDK | **17** | Required by current AGP. ⚠️ A JRE is not enough — check `javac -version`, not `java -version`. Android Studio's bundled JBR at `%ProgramFiles%\Android\Android Studio\jbr` works for `sdkmanager` but should not be `JAVA_HOME` for Gradle |
| MSVC | VS Build Tools, C++ workload | Windows desktop build only — but required, since the desktop build is the reference behavior for the OGRE upgrade (ROADMAP § 2.0) |
| Git | any | Superbuild clones dependencies |

Set `ANDROID_NDK_HOME` (or pass `-DANDROID_NDK=` explicitly). Everything below assumes it is set.

**Platform tools / ADB** must be on `PATH`. On this project's development machine ADB lives at `C:\platform-tools\adb.exe`.

## 2. The one-command build

```bash
powershell -File android/build-android.ps1
```

That runs the superbuild, builds the APK, and then **inspects the artifact** — see § 5 for why that last part is not optional. Useful flags:

- `-SkipDeps` — skip the superbuild when only game code changed.
- `-Abi x86_64` — emulator build (see § 6).
- `-Release` — release variant, still debug-signed (real signing is Phase 9).

The sections below describe what it does, for when you need to run a stage by hand.

## 3. Build the dependency superbuild

Every third-party dependency is cross-compiled once into a single prefix. This is slow the first time (OGRE dominates) and cached afterward.

```bash
cmake -S android/superbuild -B android/superbuild/build-arm64-v8a -G Ninja -DCMAKE_BUILD_TYPE=Release -DANDROID_NDK="$ANDROID_NDK_HOME"
```

```bash
cmake --build android/superbuild/build-arm64-v8a --parallel
```

Output lands in `android/superbuild/build-<abi>/out/{include,lib}`.

**Keep the build directory ABI-scoped.** A shared `build/` directory appears to work — each configure simply overwrites the last — but then whichever ABI ran most recently silently owns `out/`, and an x86_64 APK links happily against arm64 archives. The failure surfaces much later and looks like anything but a stale tree.

Useful knobs:

- `-DTL_ANDROID_API=29` — raise the minimum API level.
- `-DTL_BUILD_MYGUI=ON` — historical Phase 2 bisect aid only. Phase 5 compiles MyGUI out of the Android app and excludes its archives; desktop still uses it. `-DTL_BUILD_CAELUM=ON` is also off by default and remains replacement-bound in Phase 6; Caelum is additionally LGPLv3 and Cg-exclusive.
- `-DTL_SUPERBUILD_OUT=<path>` — relocate the install prefix.
- `-DTL_BUILD_SHADERC=OFF` — supply shaderc yourself instead of building the NDK's copy.

OIS is deliberately absent — it is desktop-only and replaced by GameActivity input plus the Game Controller library (D-006).

Android audio keeps OpenAL Soft 1.24.3 for mixing, spatialization, EFX and the existing sound-script layer. The superbuild downloads pinned Oboe 1.10.0 source, requires OpenAL Soft's Oboe backend, and disables OpenAL Soft's direct OpenSL backend. Oboe normally selects AAudio on API 27+ but retains its own older-platform compatibility path, so this does not raise minSdk. A clean configure must include `Oboe` and exclude `OpenSL` in OpenAL Soft's backend summary. Rebuild the `openal-soft` ExternalProject before using `-SkipDeps` after changing this integration:

```powershell
cmake --build android/superbuild/build-arm64-v8a --target openal-soft --parallel
powershell -ExecutionPolicy Bypass -File android/build-android.ps1 -Abi arm64-v8a -SkipDeps
```

On-device routing evidence comes from the `openal`, `OboeAudio`, and `AAudio` tags. A correct Redmi run reports backend `oboe`, `API type: AAudio`, `SharingMode: Shared`, and `PerformanceMode: LowLatency`. `SoundManager`'s `ALC_DEVICE_SPECIFIER` currently prints `OpenAL Soft`, so that application-level line alone does **not** identify the device backend. A zero xrun count at stream creation is configuration evidence only; sustained glitch/latency checks require listening while driving and across lifecycle/output-route changes.

AndroidX Games Frame Pacing 2.0.0 supplies Swappy through the Gradle/Prefab
build. The adapter uses an explicit 33,333,333 ns target (locked 30 fps), with
automatic swap-interval and pipeline modes disabled so later tuning remains
measurement-driven. A correct hardware run logs both `initialized refresh=...`
and `first Vulkan present routed through AGDK Frame Pacing` under the
`Trussline/Swappy` tag. `stats=requested` means collection was enabled; it is
not itself a frame-stability result. Capture representative `FrameStatistics`
and Perfetto data before tuning. `VK_GOOGLE_display_timing` availability can be
checked with `adb -s <serial> shell cmd gpu vkjson`.

OGRE is patched during the superbuild by three pinned scripts:

- `android/superbuild/ogre-vulkan-prerotation-patch.cmake` keeps the activity's logical landscape size separate from the portrait-native swapchain, applies matching projection/viewport/scissor transforms, and invalidates OGRE's target-specific converted projection after RTT-to-window switches.
- `android/superbuild/ogre-vulkan-lifecycle-patch.cmake` implements OGRE 14.5.2's empty Android surface callbacks so `TERM_WINDOW` releases the Vulkan swapchain/surface and `INIT_WINDOW` rebuilds them without discarding the game's `RenderWindow` state.
- `android/superbuild/ogre-vulkan-swappy-patch.cmake` routes device-extension selection, queue registration, swapchain init/destroy, acquired-frame recording and presentation through the app's narrow Swappy adapter. Bare Android CMake builds keep direct Vulkan presentation when Gradle has not supplied Prefab.

A dependency build must run after any patch changes; `-SkipDeps` is only safe for game-only edits. On a clean ABI build, the superbuild applies all three patches before OGRE configures. For an existing arm64 dependency tree, rerun the changed patch explicitly, rebuild/install OGRE, then relink the APK:

```powershell
cmake -DOGRE_SRC=android/superbuild/build-arm64-v8a/ogre-prefix/src/ogre `
      -P android/superbuild/ogre-vulkan-swappy-patch.cmake
cmake --build android/superbuild/build-arm64-v8a/ogre-prefix/src/ogre-build --target install
powershell -ExecutionPolicy Bypass -File android/build-android.ps1 -Abi arm64-v8a -SkipDeps
```

Do not assume an ExternalProject whose patch/build stamps are already complete will notice only the contents of a patch script changing. Confirm that the OGRE build actually recompiles the affected source and that Gradle relinks/packages `libRoR.so`.

Do not run the desktop `Trussline.exe` linker concurrently with Android's `stageTrusslineData` task when both consume `build-ogre14/bin`. The linker temporarily replaces `Trussline.exe`; Gradle can try to hash it in that interval and fail staging. Build desktop first, then package Android. This is a tooling race, not a source failure.

V-73 demonstrated why this rule is operationally important: an APK-only rebuild retained stale arm64 OGRE archives and emitted 2,415 `VK_SUBOPTIMAL_KHR` presents. A full dependency rebuild produced the correct Redmi transform/extents (`2`, logical `1532x720`, swapchain `720x1532`) and zero suboptimal/fatal messages over 30 seconds. V-74 then passed three Home/hot-resume surface-recreation cycles on the same arm64/Mali device with one PID and zero Vulkan errors. V-83/V-84 added the less obvious rule: `_convertProjectionMatrix()` depends on the active render target but `Frustum` caches its result, so the viewport switch must invalidate that cache after selecting the target. Otherwise a vehicle RTT can leave native UI upright while the whole 3D scene is presented 90 degrees sideways.

Phase 5 retired MyGUI from Android. `mygui-glslang-patch.cmake` and `mygui-ogre-texture-lock-patch.cmake` remain only to reproduce/bisect older Android builds when `TL_BUILD_MYGUI=ON`; normal app configuration neither finds nor links MyGUI, and Gradle excludes `mygui.zip` plus `dashboards.zip`. Do not re-enable it as the Android UI path.

### Spaces in the checkout path

shaderc is built with `ndk-build`, which is GNU make, which **cannot represent a path containing a space**. If your checkout is under something like `C:\Users\you\Rigs Port\`, the build stages shaderc through a space-free directory automatically (an 8.3 short name if the volume has them, otherwise `%TEMP%`), and says which in the configure log.

If you ever see this:

```
Android NDK: Your APP_BUILD_SCRIPT points to an unknown file: .../shaderc-src/Android.mk
```

the file is there. The space is the problem. Nothing in the message says so.

## 4. Build the app

```bash
cd android/app && ./gradlew assembleDebug \
  -PtrusslineDeps=<superbuild>/build-arm64-v8a/out \
  -PtrusslineDataRoot=<desktop-build>/bin
```

Add `-PtrusslineAbi=x86_64` for an emulator build. `trusslineDeps` must point at the `out` directory of a superbuild for the **same** ABI. `trusslineDataRoot` is required for a normal self-contained APK; omitting it deliberately stages zero bundled game-data files and is suitable only when using the debug content override.

## 5. Install and run

```bash
powershell -File android/deploy-android.ps1 -Launch
```

That installs the APK, optionally overrides game content through `run-as`, starts the activity, and tails logcat. Normal builds already contain the versioned game-data asset bundle, so `-SkipContent` is the usual path. Other flags are `-SkipApk`, `-Config <path-to-RoR.cfg>` for a verified internal test profile, and omitting `-Launch` to deploy without starting.

**Content delivery is versioned and automatic (V-26).** `build-android.ps1` finds the desktop build's data root and passes it to Gradle. Gradle stages `resources/`, `content/` and `languages/` under `assets/trussline-data/`, computes a content hash plus file/byte counts, and packages the manifest into every APK. Before native startup, `TrusslineActivity` copies a changed bundle through a private staging directory, verifies the counts, replaces the installed directories and atomically records the version. An unchanged launch reads one short marker and skips the copy. Use `-SkipBundledContent` for an assetless developer APK or `-DataRoot` to select another built layout.

The original V-26 emulator verification packaged 131 files / 118,423,682 bytes into a 129.0 MB debug APK. V-30–V-32 material cleanup reduced that to 130 files / 118,335,535 bytes. Phase 5 then removed the Android MyGUI/dashboard archives, V-126 removed Simple2's legacy reference-grid declaration, and V-127 removed inherited branding plus the unshippable community-screenshot carousel. The staged bundle is now **127 files / 98,361,352 bytes**, version `56e086af42483a6aa6e50230677c002dc5e48f8099a644da082940f5c8d0e9c1`. The final 112,161,027-byte debug APK has SHA-256 `36b3c67346333f4bfbc8f0d4866e038b7c7407cd9d9aff6011e84bfbc1aeb461`; all 552 entries are unique, the removed Android `dashboards.zip`/MyGUI pack remains absent, and no deleted logo, promo, loading-screenshot, or wallpaper-archive name survives at the APK top level or inside its resource ZIPs. Ordinary GPL base-content vehicle instrument resources are intentionally retained. The nested Simple2 archive has no active `grid` declaration. Deleted nicemetal/PSSM/general/grass Cg files remain absent. These are packaging/functional results, not phone I/O or performance measurements.

Resource archives are rebuilt from a files-only list after first removing the old ZIP. This is load-bearing: `cmake -E tar` otherwise updates an existing archive, preserving deleted shaders and allowing duplicate entries. The loose `managed_materials` runtime tree is an exact mirror for the same reason. Fresh profiles create writable empty directories (`cache`, `thumbnails`, saves, screenshots, scripts, projects and repository attachments) explicitly at startup rather than relying on ZIP directory entries.

⚠️ **Bundle the built data, not the repository's `resources/` directory.** The build packs each resource directory into a `.zip` and OGRE reads the archives; using the loose source tree gets you `FileNotFoundException: … resources/skeleton.zip`, which looks like missing content rather than the wrong layout.

⚠️ **Do not push to a device path from Git Bash.** MSYS rewrites anything resembling an absolute path into a Windows one, so `adb push … /sdcard/…` silently targets nonsense and eventually dies with `std::bad_alloc` after minutes of apparent progress. Use PowerShell, or set `MSYS_NO_PATHCONV=1`.

### Why not the external files directory?

Because it works on an emulator and fails on real hardware — the worst combination, since it looks solved until someone plugs a phone in. On Android 11+:

- `adb push` cannot create directories under `Android/data` at all: `remote secure_mkdirs() failed: Operation not permitted`.
- `adb shell mkdir` *can* — but those directories are owned by `shell` with mode `0770`, so **the app cannot read what was pushed into them**. The game reports `FileNotFoundException` for files that `adb shell ls` shows plainly.
- `run-as` cannot repair it either: it doesn't get the app's FUSE view of external storage and can't even traverse `/sdcard/Android`.

Internal storage has none of these problems. The production first-run extractor runs as the app's own uid; the `run-as` route remains only as a debuggable-build override for rapid iteration.

By hand:

```bash
adb install -r android/app/app/build/outputs/apk/debug/app-debug.apk
```

```bash
adb logcat -s Trussline:V OGRE:V AndroidRuntime:E
```

Symbolize a native crash by piping logcat through `ndk-stack`:

```bash
adb logcat | $ANDROID_NDK_HOME/ndk-stack -sym app/build/intermediates/cxx/Debug/obj/arm64-v8a
```

## 6. Troubleshooting

### The APK builds fine and the app dies on launch

This is the normal Android failure mode, and the reason `build-android.ps1` and CI both inspect the artifact rather than trusting a green build. Known causes, with the symptom each produces:

| Symptom in logcat | Cause | Fix |
|---|---|---|
| `ClassNotFoundException: com.google.androidgamesdk.GameActivity` | `android:hasCode="false"` — the loader was told there is no dex, so `DexPathList` is empty | `hasCode="true"`; GameActivity is a real Java class, unlike `NativeActivity` |
| Same message, but with `Suppressed: NoClassDefFoundError: androidx/appcompat/app/AppCompatActivity` | GameActivity extends `AppCompatActivity` and the AAR does not bundle it | add `androidx.appcompat:appcompat` |
| `UnsatisfiedLinkError` on a GameActivity JNI method | the AAR's static archive was linked without `--whole-archive`, so unreferenced JNI symbols were dropped | link with `-Wl,--whole-archive` |
| `couldn't find "libRoR.so"` | debug postfix produced `libRoR_d.so` | `DEBUG_POSTFIX ""` on Android |
| No entry point, exits immediately | GameActivity was not found at CMake configure time, so `android_main` was never compiled in | check Prefab is enabled and `CMAKE_FIND_ROOT_PATH` is **not** overridden |

Read the **whole** exception, including the `Suppressed:` block. The top-level message names the class Android was asked to load, not the class that was actually missing — the first two rows above are the same error text with entirely different causes.

### ADB reports no devices

Encountered on this project's setup (2026-07-31) — worth working through in order, cheapest first:

1. **Confirm the daemon is up and re-check.** A cold `adb` start can miss a device that was already plugged in.
   ```bash
   adb kill-server; adb start-server; adb devices -l
   ```
2. **Check the USB mode on the phone.** Pull down the notification shade, tap the USB notification, and select **File transfer / MTP** (or **PTP**). "Charging only" will not expose ADB. If Windows shows the phone as a drive letter but `adb devices` is empty, this is usually the cause.
3. **Confirm USB debugging is actually on.** Settings → About phone → tap *Build number* seven times → back → System → Developer options → **USB debugging**.
4. **Accept the RSA prompt.** The first connection shows an "Allow USB debugging?" dialog *on the phone*. Until you tap Allow, the device appears as `unauthorized` or not at all. Tick "Always allow from this computer". If the dialog never appears, revoke and retry: Developer options → **Revoke USB debugging authorizations**, then replug.
5. **Try a different cable and port.** Charge-only cables are extremely common and produce exactly this symptom. Prefer a rear-panel USB port over a hub.
6. **Windows driver.** If the device doesn't appear under `Get-PnpDevice -Class AndroidUsbDeviceClass`, Windows lacks a driver. Install the OEM USB driver, or Google's USB Driver via SDK Manager → SDK Tools → *Google USB Driver*, then update the driver in Device Manager.
7. **Wireless debugging as a fallback** (Android 11+): Developer options → Wireless debugging → Pair device with pairing code.
   ```bash
   adb pair <ip>:<pairing-port>
   ```

### Superbuild fails on a dependency

Build that dependency alone to get readable output — the superbuild interleaves logs across parallel targets:

```bash
cmake --build android/superbuild/build-arm64-v8a --target <name>
```

### App launches then immediately exits

Almost always Vulkan surface or lifecycle related. Check logcat for the OGRE render-system init sequence first, then confirm the device actually reports Vulkan support:

```bash
adb shell pm list features | grep vulkan
```

## 7. Emulator builds

The wired Redmi is the preferred execution target for arm64, Mali, performance, and Gate 1 evidence; the emulator remains useful for x86_64 functional iteration. Use serial `XSPJKJYX9DR4MBYD` whenever both appear. At the V-126 handoff the phone is online, Trussline is force-stopped, the recovery marker is absent, and the ordinary menu preset is restored. V-75's terrain pressure event is diagnosed and mitigated by the Android 1024 survey-map default (V-77/V-78/V-87; HANDOFF.md §5.3).

```bash
powershell -File android/build-android.ps1 -Abi x86_64
```

The superbuild prints a loud warning for x86_64 rather than failing, so an x86 artifact can never be quietly mistaken for a shipping build.

An **arm64 AVD will not run on an x86_64 host** — the emulator rejects it outright ("Avd's CPU Architecture 'arm64' is not supported by the QEMU2 emulator on x86_64 host"). That is the whole reason an x86_64 build exists; there is no way to test the shipping ABI under emulation on this hardware.

**What the emulator can and cannot tell you.** It *can* validate that the code builds, that OGRE initializes its Vulkan RenderSystem, that shaders compile, that small scenes render, and that the Android lifecycle is handled — which is most of Spike A's functional half. It **cannot** validate Vulkan driver quirks on real GPUs, thermal throttling, frame pacing, or sustained performance. The current API-36 AVD also faults in host-visible Vulkan staging on terrain-sized uploads with both host `gfxstream` and SwiftShader (V-23/R-26), so a failed large-resource scene is not currently actionable as a production-driver failure. **No Gate 1 evidence may come from it** (D-013); the framerate thresholds are meaningless on host-GPU-backed emulation.

Installed system images: `android-33/35/36/36.1`, all `x86_64`. Relevant AVDs: `Trussline_Phone_API36` and `Pixel_7_Auto`.

```bash
emulator -list-avds
```

For a deterministic terrain attempt, install `android/tests/terrain-smoke-RoR.cfg` as the app's internal `config/RoR.cfg`. Use the verified route—an external-storage push can succeed while the app keeps reading an older internal profile:

```powershell
powershell -File android/deploy-android.ps1 -SkipApk -SkipContent `
  -Serial XSPJKJYX9DR4MBYD -Config android/tests/terrain-smoke-RoR.cfg
```

The preset selects `simple2.terrn2`, disables optional scene systems, and explicitly caps `gfx_surveymap_resolution=1024`. V-77 produced a visible Redmi terrain frame for 60 seconds with peak GL/PSS of 495,024/759,242 KB and zero fatal/suboptimal Vulkan messages. Do not remove the cap casually: the monitored 4096 path reached 2,070,220 KB GL and 2,337,908 KB PSS, causing low-memory thrashing and framework failure (V-75/R-26).

For the corresponding animated-vehicle smoke, install `android/tests/vehicle-smoke-RoR.cfg` with the same `-Config` option. It selects Simple2, spawns and enters `b6b0UID-semi.truck`, retains the Android-safe rendering limits, disables only `ui_legacy_truck_renderdash`, orbits at 12 degrees/second, requests one in-engine screenshot eight seconds after actor entry, and enables the zero-default 12-second powered-motion sequence. That sequence injects normal actor-simulated throttle/brake/steering values; it does not bypass or alter the production engine, hydro, wheel, solver, flexbody or render paths. V-87 measured 46.761 m travel, 85.382 rad first-wheel rotation, ±0.35 steering, braking to 0.089 m/s, final GL/PSS 496,008/769,941 KB, five coherent landscape captures, and zero fatal/suboptimal/Vulkan errors. Restore `android/tests/pssm-resource-RoR.cfg` afterward through `-Config`. These bounded runs are functional/resource-envelope evidence, not sustained thermal, control-feel or interactive Gate 1 measurements.

For the full teardown regression, use `android/tests/vehicle-unload-RoR.cfg`. It loads the same terrain/vehicle, drives for two seconds, then the zero-default `diag_auto_unload_terrain_delay=5` enqueues the existing production terrain-unload message. Success requires `Requested terrain unload 5.00 seconds after actor entry`, `sim_state` returning to 0, `app_state` returning to 1, `Terrain unload completed`, the same live PID/top-resumed activity, and no fatal/Vulkan/assertion match. The diagnostic performs no cleanup itself. Restore the PSSM preset and force-stop afterward.

That vehicle preset also exercises V-92's Android physics-worker setup. Find the `TrussPhysics` TID with `adb -s <serial> shell ps -T -p <pid>`, then read `/proc/<pid>/task/<tid>/status`. On the Redmi, `Cpus_allowed_list` must be `6-7`; startup logs the original mask and every capacity used to choose it. `thermal listener active` verifies registration. `ADPF hint session active` plus `ADPF first work-duration report ... result=0` is the success sequence on a supporting device. The Redmi instead reports `session creation rejected`; Android permits null for an unsupported device, so record that as a capability result rather than claiming ADPF is active. V-122 now supplies the sustained Perfetto/thermal evidence on this phone; a short mask check still does not replace it, and ADPF success still requires another device.

For interactive input, install `android/tests/vehicle-input-RoR.cfg`. It spawns/enters the Daf without `diag_vehicle_auto_drive`, so GameActivity/Paddleboat/touch input is the only control source. V-125 retains V-124's defaults: left stick steering; R2/L2 throttle/brake; X ignition; A starter; B parking brake; Y vehicle Stats; right stick camera orbit; D-pad Up curated vehicle cameras; Down camera reset; Left/Right indicators; Select/View survey-map cycle; Start pause/menu; LB/RB shift down/up; L3 horn; R3 lookback. The Controller settings surface enumerates the active Paddleboat device and persistently remaps all 22 button slots in `files/controller.map`. Keyboard WASD/X/Enter/P/T/F fallbacks remain. ADB `input keyevent` verifies digital edges, but does not verify physical-axis feel or Bluetooth/USB reconnect behavior.

The Android HUD also accepts up to eight raw touch pointers. It selects truck, aircraft, boat or machinery controls from the active actor, with wheel/tilt steering, pedals, clutch/shifts, yoke/rudder/throttles, twin sticks or eight machinery sliders, and a safe-inset Commands 1–12 drawer. Edit/scale/reset settings persist four vehicle-class presets in `files/mobile-controls.cfg`; old unqualified layout keys migrate to truck. The Controls page now exposes only auto-accelerate, the active vehicle-class layout, control scale, move/reset actions and the machinery-control style. The obsolete Efficiency/Balanced/Quality control tiers and separate battery-saver cap are no longer present, so Graphics owns the sole LOW/MEDIUM/HIGH quality selector. Android Game Text Input supplies IME text to Dear ImGui. V-125's hardware touch route reaches the real terrain/vehicle selectors, moves the Daf through `InputEngine`, opens pause and exits cleanly. Exit must log `main() returned 0` and `APP_CMD_TERM_WINDOW`, remove the Activity without ANR, and end the process; a relaunch must receive a new PID because inherited OGRE singletons are process-lifetime and not re-entrant. Restore `pssm-resource-RoR.cfg` and force-stop afterward.

Before building Android, run `python tools/verification/verify_mobile_settings.py`. V-185 locks the normal phone contract at one LOW/MEDIUM/HIGH Graphics selector plus 4 Audio, 7 Gameplay, 5 Interface and 3 General CVar-backed choices. It also verifies the six-item GAME rail and representative desktop/config-only controls, so simplification cannot regress by deleting behaviour or by leaking expert controls back onto the phone.

For active-physics lifecycle checks, launch that preset, record `pidof org.trussline.game`, send `KEYCODE_HOME`, and relaunch the activity. V-90 added a precise success marker between surface loss and the blocking wait: `[RoR|Android] Physics task synchronized before native-window wait.` A valid cycle has `APP_CMD_TERM_WINDOW`, that marker, then `APP_CMD_INIT_WINDOW`, with the same PID and no fatal/Vulkan error. Repeat at least three times. Do not use the vehicle motion totals from a pause-heavy run: the diagnostic phase timer is wall-clock based and can skip control phases while the app is backgrounded. Run motion evidence uninterrupted.

Process-death recovery uses `files/savegames/autosave.sav` plus `files/session-restore.pending`; both are private internal files. To test V-91, enter a vehicle, send Home, confirm the log says `Session checkpoint ready`, then use `adb shell am kill org.trussline.game` while it is backgrounded. A cold launch should use a new PID, log `Recovering autosave after background process death`, load the saved terrain and vehicle, and remove the marker. Do not use `force-stop` for the kill step: that models an explicit user stop and Android is allowed to suppress later launch behavior. A normal Home/relaunch with the same PID must instead log `Hot resume completed; process-death checkpoint consumed` and must not auto-restore on the next cold launch. Missing/corrupt saves are one-shot failures because startup removes the marker before queueing the load.

For a shader-only nicemetal regression that avoids terrain-sized uploads, copy `android/tests/nicemetal-resource-RoR.cfg` the same way. Its `diag_preset_materials` value loads all six opaque/transparent damage/no-damage/simple templates and explicitly loads every vertex/fragment program in their supported techniques. Success is six `Diagnostic material loaded` lines with no assertion or shader-compiler error. Restore `android/tests/pssm-resource-RoR.cfg` afterward to leave the app at the ordinary menu.

### 7.1 Physical-device performance capture (V-97)

Use the performance preset, not `vehicle-smoke-RoR.cfg`: the smoke preset's automatic screenshot and camera orbit create large diagnostic stalls. Deploy and launch the uncontaminated 60-second moving-Daf profile, wait until `DONE LOADING VEHICLE`, then start a bounded capture:

`vehicle-performance-all-lights-RoR.cfg` is the V-123 regression variant of the same workload. It explicitly enables every vehicle light source so terrain pass filtering and lamp cost remain covered. `terrain-light-mask-RoR.cfg` is the stationary parking-brake A/B preset used for pixel-stable luminance comparisons.

```powershell
powershell -File android/deploy-android.ps1 -SkipApk -SkipContent `
  -Serial XSPJKJYX9DR4MBYD -Config android/tests/vehicle-performance-RoR.cfg -Launch

powershell -File android/tests/capture-performance.ps1 `
  -Serial XSPJKJYX9DR4MBYD -DurationSeconds 20 -ShowOverlay
```

`capture-performance.ps1` refuses emulators and requires an already-running app. It captures a Perfetto trace, before/after thermal and thread state, display metadata, Swappy histograms/timings and a trace hash into a timestamped `docs/evidence/performance` directory. `-ShowOverlay` sends the Android `F` pulse for the existing ImGui performance panel and restores its prior state afterward; the panel shows current/average/p95/max over 240 frames, the over-budget count, and a 33.33 ms target line. Omit the switch when the overlay itself would contaminate the measurement.

For a short post-change comparison across the complete legal base-content pool, use the matrix runner. It derives every case from the exact LOW/MEDIUM/HIGH configs, deploys only the config between launches, supports 1-4 diagnostic actors, and invokes the same physical-device Perfetto capture. Its defaults are intentionally bounded comparisons, not a thermal soak:

```powershell
powershell -File android/tests/run-performance-matrix.ps1 `
  -Serial XSPJKJYX9DR4MBYD -DurationSeconds 8 -SettleSeconds 10
```

The default cases are terrain-only, Daf, Agora, water, 2x/4x Daf, MEDIUM shadows and HIGH. Additional HIGH A/B scenarios can isolate reflection and full-resolution vehicle-camera cadence. HIGH automatically receives at least twenty seconds of settling even when `-SettleSeconds` is lower: V-181 measured recurrent auxiliary-target warm-up stalls before that point. Each scenario writes `scenario.json` with its actual settle time and config hash. Results land under `docs/evidence/performance-matrix/<timestamp>`.

The audited base pool is flat, so non-flat geometry coverage uses a deterministic test-only data root rather than questionable community content. Generate, deploy, and run it explicitly:

```powershell
python tools/assets/generate-performance-relief.py `
  --source-root build-ogre14/bin `
  --output-root build/performance-relief-data

powershell -File android/deploy-android.ps1 `
  -Serial XSPJKJYX9DR4MBYD -SkipApk `
  -DataRoot build/performance-relief-data

powershell -File android/tests/run-performance-matrix.ps1 `
  -Serial XSPJKJYX9DR4MBYD -Scenario low-relief `
  -DurationSeconds 8 -SettleSeconds 20

powershell -File android/tests/run-performance-matrix.ps1 `
  -Serial XSPJKJYX9DR4MBYD `
  -Scenario low-heavy-relief,medium-heavy-relief `
  -DurationSeconds 8 -SettleSeconds 20

powershell -File android/tests/run-performance-matrix.ps1 `
  -Serial XSPJKJYX9DR4MBYD -Scenario low-prop-grid `
  -DurationSeconds 8 -SettleSeconds 20
```

The original archive remains byte-stable: a 1025x1025 8-bit mathematical heightmap with 180 m vertical range and one audited GPLv3 Simple2 terrain layer. V-183 adds two separate 16-bit, 2048x2048 m / 320 m vertical-range stress packs. LOW uses three normal/specular layers, two 512x512 blendmaps and `MaxPixelError=1`. MEDIUM uses the identical relief with two layers and `MaxPixelError=2`, retaining its PSSM cascade and tonemapping inside the reference stack's terrain-sampler envelope. A four-layer LOW probe and a three-layer PSSM probe both returned `VK_ERROR_DEVICE_LOST`; never count the former's automatic normal-mapping fallback as a passing optimization. All generated packs are test-only and excluded from the shipping content manifest. Restore `build-ogre14/bin` and `quality-low-RoR.cfg` through `deploy-android.ps1` afterward. The accepted V-183 LOW/MEDIUM captures are summarized under `docs/evidence/performance-matrix/20260808-221615-heavy-relief`. Production-art terrain/object density and another physical GPU remain real breadth gates; an emulator is not a substitute.

V-184 also emits the test-only `trussline-performance-prop-grid.zip`: a flat 2048x2048 m terrain with 268 deterministic, GPL-audited `bigsign_empty` props, a 180 m clear spawn radius and 550 m per-object render distance. The supplemental LOW scenario enables `diag_overdraw_stats` so the same capture records the visible batch/triangle envelope. Its accepted Redmi capture is summarized under `docs/evidence/performance-matrix/20260808-223342-prop-grid`. This is a moderate-density culling/submission probe, not a substitute for production-art material diversity, vegetation or traffic.

For the retained dynamic-resolution composition probe, deploy `android/tests/drs-presentation-RoR.cfg`. It forces a 0.70 render scale (1120x504 on the 1600x720 Redmi) while retaining the LOW vehicle scene and touch HUD. It is diagnostic-only: V-182 confirmed that direct view scale clips and the tested SurfaceControl/framework/parent transforms still leave blank panel regions on MIUI/BLAST. All production presets must continue to set `gfx_dynamic_resolution=false` unless a panel-correct path is separately device-verified and measured.

Evaluate one or more completed matrices against the locked LOW/MEDIUM/HIGH gates with:

```powershell
& android/tests/evaluate-performance-gates.ps1 `
  -EvidenceRoot @(
    'docs/evidence/performance-matrix/20260808-203600'
  ) `
  -OutputPath 'docs/evidence/performance-matrix/gate-report.json'
```

The policy lives in `android/tests/performance-gates.json`: every tier requires at least 29.90 effective fps, frame p95 no greater than 36 ms, frame p99 no greater than 40 ms, a surviving app PID, clean fault logs and physical Vulkan hardware. It also validates the scenario's `RoR.cfg` against the tier's function/budget contract, so a capture cannot pass by silently disabling particles, skidmarks, live vehicle cameras or a higher-tier feature. LOW/MEDIUM require at least ten seconds of settling; HIGH requires twenty. LOW must pass terrain-only, Daf, Agora, water, generated relief, 2x Daf and 4x Daf. MEDIUM must pass Daf on the entry device or better. HIGH must pass Daf on a physical GPU family distinct from LOW, and at least two physical GPU families are required before multiplayer. The script exits non-zero while any pre-multiplayer gate is waiting or failed; use `-AllowIncomplete` only to write an interim report. It never treats an emulator or software renderer as breadth evidence.

The debug build emits Android ATrace scopes named `Trussline.Frame`, `.PhysicsSync`, `.SimSnapshot`, `.PhysicsLaunch`, `.SceneAndGui`, `.RenderOneFrame`, `.VideoCameraRTT` and `.EnvmapFace0` through `.EnvmapFace5`. The last seven isolate auxiliary scene renders from the main view. It also emits a 300-sample Swappy CPU/GPU timing window plus pacing histograms. Release builds disable the debug timing tracer and frame-start statistics overhead while retaining Swappy presentation. Analyze a captured trace with the official Perfetto trace-processor launcher and the copied SQL file:

```powershell
python <path-to-trace_processor.py> query `
  -f android/tests/performance-summary.sql `
  docs/evidence/performance/<stamp>/trussline-<stamp>.perfetto-trace
```

Always inspect the query's `surface_layer_inventory` rows before accepting its SurfaceFlinger rate: the Redmi exposes Trussline's actual-frame timeline under `/system/bin/surfaceflinger` with a null layer name, but another Android build may label it differently. V-97's clean 20-second capture (`20260802-015439`, SHA-256 `91ef85528d0495056c92576d45e920d36d8284654def2881a8cbd00f5af4211d`) measured 601 frames at 33.377 ms mean / 29.961 fps, frame p50/p95 33.201/34.270 ms, render p50 29.669 ms, physics-sync p95 0.010 ms, and `TrussPhysics` residency only on CPUs 6-7. The 48.2→49.1 C CPU/GPU movement and `none` thermal status are bounded diagnostic observations, not a 20-30 minute post-throttle result.

Two caveats from the first human-driven capture (V-98, `20260802-084655`): the script's fixed 64 MB ring buffer holds roughly 30-40 s of this device's trace data, so a longer capture retains only the tail and can lose the initial process-tree scan, leaving `process.name` NULL. The current capture script records SurfaceFlinger's start/end PID in metadata, and current `performance-summary.sql` prefers a named SurfaceFlinger owner then falls back to the largest NULL-layer timeline; verify that fallback's PID against metadata before accepting it. V-98's directory retains the older explicit `analyze_frames_by_pid.py` reconstruction for provenance. The official trace processor is also available as the pip `perfetto` package (its `TraceProcessor` API runs `performance-summary.sql` unchanged, downloading `trace_processor_shell` on first use) if the standalone launcher script is not on the machine.

For the mixed-control endurance preset introduced by V-122 and bounded by V-124, install `android/tests/vehicle-endurance-RoR.cfg`, launch, and immediately start a 1,800-second capture without the overlay. It reserves 120 seconds before `diag_vehicle_auto_drive` takes over for 1,680 seconds of continuous turning-loop input. The script supplies ordinary production throttle/steering only; it never teleports or resets the actor:

```powershell
powershell -File android/deploy-android.ps1 -SkipApk -SkipContent `
  -Serial XSPJKJYX9DR4MBYD -Config android/tests/vehicle-endurance-RoR.cfg -Launch

powershell -File android/tests/capture-performance.ps1 `
  -Serial XSPJKJYX9DR4MBYD -DurationSeconds 1800
```

V-122 (`docs/evidence/performance/20260803-074421`) completed the original drift-prone workload in surviving PID 9096 with thermal status `none`. The retained 41.322-second tail measured 1,235 frame markers at p50/p95 33.251/34.707 ms and a PID-anchored SurfaceFlinger rate of 30.170 fps; `TrussPhysics` remained only on CPU6/7. V-124 replaces only the future preset's steering workload and camera/controller surface; it does not rewrite V-122's evidence. Validate the new route first with `vehicle-route-RoR.cfg`: its 120-second reference run stayed within 24.072 m and braked to 0.002 m/s. See `docs/evidence/V-124-controller-camera/analysis-notes.md`.

After any capture, restore `android/tests/pssm-resource-RoR.cfg`, force-stop `org.trussline.game`, and confirm `files/session-restore.pending` is absent. V-122 closes the first reference-preset thermal-endurance run; V-124 closes AI-side camera recovery and bounds the future route. Audio listening, subjective controller feel, touch/remapping, device breadth, supporting-device ADPF, lifecycle torture and TSAN remain open.

### 7.2 Solver C-ABI seed

The standalone Spike B seed builds the same C-compatible solver boundary for the host and Android without rebuilding the game. Its CTest suite also checks the OGRE-free scalar/vector/AABB value layer. It is a functional/extraction test, not full-solver or device-performance evidence:

```powershell
cmake -S android/solver -B build-solver-seed -DCMAKE_BUILD_TYPE=Release
cmake --build build-solver-seed --parallel
ctest --test-dir build-solver-seed --output-on-failure
android\spike-b\build-and-run.bat emulator-5554
```

`build-and-run.bat` remains the emulator-only convenience wrapper. Physical solver work uses ABI-scoped CMake trees and an explicit serial; `compare-trajectories.ps1` and `thermal-soak.ps1` require `-AllowPhysicalDevice`, preventing accidental phone use. See [`android/solver/README.md`](android/solver/README.md) for the commands and exact partial scope.

For NDK-side contract checks, build the Android solver tree and run `trussline_sim_value_types_test`, `trussline_collision_world_storage_test`, `trussline_point_collision_runtime_test`, `trussline_physics_step_scheduler_test`, `trussline_differentials_test`, `trussline_thread_pool_test`, `trussline_ref_counting_ptr_test`, `trussline_slide_node_math_test`, `trussline_cmd_key_inertia_test`, and `trussline_triangle_transform_test` on the chosen target. V-36/V-39–V-56/V-89/V-105–V-117 verified the same contracts on MSVC and NDK Clang; V-89 ran the scheduler unit and V-105–V-117 ran collision-world/point-response paths on the arm64 Redmi. They cover the POD/timer/input/serialized values, renderer-independent collision values, spatial hashing, box lookup/containment/lifecycle, decoded-mesh/triangle construction, event filtering/broadphase, node box/triangle response and transforms, point correction, ray and surface-height queries, intra/inter-actor point detection and response, the post-speed fixed-step ceiling, scalar ApproxMath, differential torque, real ThreadPool work, intrusive ownership, slide-node math, command inertia, and dynamic-collision triangle math.

The host suite has **twenty tests**. `solver_collision_world_storage` allocates the production million-bucket storage and covers decoded-mesh/triangle construction, value records, hash/box/filter/lifecycle behavior, independent box and triangle contacts, box/triangle point correction, triangle/terrain ray hits, and box/triangle/cutoff surface heights. `solver_point_collision_runtime` drives the production kd tree through partner churn and cached refresh, then verifies intra/inter-actor triangle response and force transfer (V-116). `solver_production_manager` force-links the production manager over three actors, installs a hashed virtual event box, physical box, and physical triangle, and produces one `CalcEventBoxes` enter/classic callback plus four box and four triangle contacts while the third actor free-falls (V-104/V-110–V-115). `solver_production_wheels` executes production `CalcWheels`; `solver_production_trajectory` steps the production force loop; `solver_tlscene_loader` covers the real-vehicle scene loader; and the standalone header tests keep production types renderer-independent. Every solver-tree build compiles **`ActorForcesEuler.cpp`, `Actor.cpp`, `ActorManager.cpp`, and `CollisionWorldStorage.cpp`** together in `trussline_forces_euler_standalone` on MinGW-GCC, MSVC, and NDK Clang arm64-v8a/x86_64. `solver_dependency_boundary` keeps those constraints compile-enforced. The manager adapter is sequential and still has no manager-integrated inter-point runtime, disposal/frame-side scheduling, or threading evidence.

**V-111 collision-world update.** `trussline_collision_world_storage_test` now also compiles the shared production `PrimitiveCollision.cpp` and exercises a physical box contact, verifying upward force, ground-model identity, and forced-camera output. `trussline_production_manager_smoke` installs both the V-110 virtual event box and a physical box around actor 42; four fixed substeps produce `event_enters=1 callbacks=1 box_contacts=4 dy=-1.43051e-05/0`. MinGW, MSVC, NDK arm64 on the Redmi, and NDK x86_64 on the emulator print identical results; the host suite remains **19/19**. The harness now has physical node/box response, but still no extracted triangle-matrix response, point/inter-actor detector, disposal/frame scheduling, or threading evidence.

**V-112 collision-world update.** Triangle transforms now live in storage through `SimMatrix3`: application builds alias the exact OGRE type, while standalone builds use the audited OGRE-14.5.2 operation order. The direct gate reports `box_contacts=1 triangle_contacts=1`. The three-actor manager smoke reports `event_enters=1 callbacks=1 box_contacts=4 triangle_contacts=4 dy=0/0/-1.43051e-05` identically on MinGW, MSVC, Redmi arm64, and emulator x86_64. `collisionCorrect`, ray/surface queries, point/inter-actor detection, and live terrain-object contact remain outside this evidence.

**V-113 collision-world update.** The complete production `collisionCorrect` point query now lives in `CollisionWorldStorage`; the application wrapper supplies a C-style callback that dispatches through the existing AngelScript path. The extraction preserves hash-bucket traversal, immediate box-position mutation before later elements, strict refined/self-rotated containment, event/cache and forced-camera behavior, nearest enabled-triangle selection, and the original 10 cm projection threshold. The direct gate reports `corrections=2 callbacks=1` for independent box and triangle cases, identically on MinGW, MSVC, Redmi arm64, and emulator x86_64. Both host suites remain **19/19**; full desktop and arm64 APK builds plus fresh Simple2/Daf cold loads pass. Ray/surface-height queries, triangle resource construction, point/inter-actor detection, and live terrain-object contact remain outside this evidence.

**V-114 collision-world update.** `CollisionWorldStorage::intersectsTris` now owns the production ray-length cell stepping, repeated-hash suppression, enabled-triangle traversal, two-sided triangle test, and first sub-unit hit return. The Möller–Trumbore arithmetic follows OGRE 14.5.2 operation order, and application operands remain the actual renderer vectors through `SimVec3`. The direct gate reports `ray_hits=1` for a hit at parameter 0.5 plus one miss, identically on MinGW, MSVC, Redmi arm64, and emulator x86_64. Both host suites remain **19/19**; full desktop and arm64 APK builds plus fresh Simple2/Daf cold loads pass. Terrain-ray sampling, surface-height composition, triangle resource construction, point/inter-actor detection, and live terrain-object contact remain outside this evidence.

**V-115 collision-world update.** `CollisionWorldStorage::intersectsTerrain` now samples a caller-owned terrain-height function with the original normalized direction and 0.1 m stepping; the app wrapper passes the live `Terrain` through a C-style callback. `getSurfaceHeightBelow` samples live terrain once in the wrapper, then storage preserves the ordered box/triangle scan, rotated-box ray/AABB arithmetic, strict height cutoff, and highest-surface selection. The direct gate reports `terrain_ray_hits=1 surface_queries=3` for terrain hit/miss plus box, triangle, and cutoff cases, identically on MinGW, MSVC, Redmi arm64, and emulator x86_64. Both host suites remain **19/19**; full desktop and arm64 APK builds plus fresh Simple2/Daf cold loads pass. Point/inter-actor detection, triangle resource construction, and live terrain-object contact remain outside this evidence.

**V-116 point-collision update.** `trussline_point_collision_runtime_test` constructs three real Actors and runs the existing `PointColDetector`, `ResolveInterActorCollisions`, and `ResolveIntraActorCollisions`. It covers broadphase partner exit/re-entry, same-partner cached-position refresh, actor/node indexing, inter mesh/ground state, intra retry scheduling, and conserved summed force across each response. All four environments print identical output; host CTest is **20/20** and the full desktop target links. Triangle resource construction, manager-integrated point response, live terrain-object contact, disposal/frame scheduling, and threading evidence remain outside this result.

**V-117 collision-construction update.** `CollisionWorldStorage::addCollisionTri` owns production basis/normal/transform construction, padded AABB, clamped hash-cell insertion, world bounds, and aligned triangle/transform storage. `addCollisionMeshData` consumes flat renderer-decoded arrays and owns original-order triangle generation plus mesh ranges/counts/output IDs. The application wrapper now only creates and decodes the OGRE resource, calls storage, and releases it. The direct gate constructs its real triangle through this path and preserves every prior response/query result identically across all four environments; host CTest is **20/20**. Full desktop/APK builds pass, and APK `4477e11a…f3ca65` cold-loads Simple2 + Daf on Redmi with zero fault matches. Live terrain-object contact, manager-integrated point response, disposal/frame scheduling, and threading evidence remain outside this result.

**V-118 manager-task update.** `ActorManager::LaunchPhysicsSimulationTask` now owns the production dedicated-worker lambda that calls `UpdatePhysicsSimulation`; `UpdateActors` retains launch → total-time update → optional synchronous join, and `SyncWithSimThread` remains the common join point. The three-Actor manager gate queues four real substeps through this path and joins before checking its unchanged event/box/triangle/free-fall result. MinGW, MSVC, Redmi arm64, and emulator x86_64 print identical output; both host suites remain **20/20**. Full desktop/APK builds pass, and APK `92837b45…cbbc6bf` cold-loads Simple2 + Daf on Redmi with zero fault matches. Live TID 29499 is named `TrussPhysics` and restricted to CPU 6–7. This is launch/join coverage, not TSAN or a race-freedom claim; actor disposal and human thread review remain open.

**V-119 Actor-lifetime update.** `Actor::DisposePhysicsResources` is the standalone-visible tail used by application `dispose()` at its original location. It owns both point detectors, transfer/differential resources, solver arrays/counters, and the final `DISPOSED` transition. `solver_actor_physics_disposal` builds a real Actor, installs every pointer-owned physics family, holds the required outer intrusive owner while detector back-references are deleted, validates the transition, and runs the real destructor. All four environments print identical output; host CTest is **21/21**. Full desktop/APK builds pass, and APK `f0e2290c…cf992ab4` cold-loads Simple2 + Daf at PID 30340 with zero fault matches. The mixed script/audio/renderer/rail teardown and manager-vector removal are still application-only and are not covered by this test.

**V-120 manager-lifetime update.** `ActorManager::DeleteActorInternal` and `CleanUpSimulation` now compile standalone. Application network/script/full-dispose order is unchanged; only standalone disposal calls V-119's physics-owned tail. The manager gate holds an external Actor owner, verifies cross-Actor FreeForce pruning, middle-vector removal/reindexing, repeated-delete no-op, cleanup reset, and real destructor execution for all three Actors. All four environments retain the exact manager output and host CTest remains **21/21**. Full desktop/APK builds pass, and APK `ccea5495…69fdbb52` cold-loads Simple2 + Daf at PID 31216 with zero fault matches. This does not cover full renderer/script/audio teardown or prove race freedom.

**V-121 live-unload update.** `diag_auto_unload_terrain_delay` is a zero-default reproducibility aid that queues the existing unload message only after actor entry. On Redmi PID 31641, `vehicle-unload-RoR.cfg` loaded Simple2 + Daf, ran normal physics/auto-drive, requested unload at 5.00 s, completed the full application cleanup, returned `sim_state` 1→0 and `app_state` 2→1, and stayed top-resumed in the menu with zero fault matches. Full desktop/APK builds pass; APK `f99a9e5c…f0a9935` is 134,120,990 B and host CTest remains **21/21**. This is one bounded unload, not repeated lifecycle or TSAN evidence.

ThreadSanitizer is still a required Phase 4 exit criterion, but there is no working TSAN execution environment on this host today. The registered WSL Ubuntu instance is missing its backing `ext4.vhdx`. NDK 27's TSAN runtime crashes before test code on both available Android targets (arm64 SIGSEGV; x86_64 runtime CHECK failure). Record those as infrastructure/runtime failures, never as a clean race run. Continue the source-level snapshot audit and rerun desktop TSAN when WSL/Linux is repaired.

**Exercising the real solver, not just building it.** Since V-71 the production loop DOES run under automation: `trussline_production_trajectory` builds a real `Actor` from a TLSCENE (via `android/solver/harness_actor_factory.cpp`), steps `CalcForcesEulerPrepare`/`Compute` on a flat plane with the real extracted `primitiveCollision`, and is compared bit-for-bit between MSVC and NDK Clang by `compare-trajectories.ps1 -HostExecutable/-AndroidExecutable`. V-103's TLSCENE5 reconstructs four wheels per bundled vehicle and executes the existing production `CalcWheels`; `--wheel-smoke` provides a hermetic torque/retorque/force check. The four strict Daf/Agora idle/steered comparisons on the wireless-attached arm64 Redmi with `-Serial XSPJKJYX9DR4MBYD -AllowPhysicalDevice -AbsoluteTolerance 0` remain bit-identical across all 2,226 coordinates. V-72's earlier release-style `--benchmark 100000 <scene> 67 [steer]` measured the narrower production-loop lower bound at about 34.9 us/step (Daf) and 39.1 us/step (Agora), or 7.0%/7.8% of the 500 us window; do not apply those figures to the widened V-103 scope without remeasurement. Engine/differential drive state, commands, triggers, water, landuse, collision/event boxes, and rim metadata remain unexercised. For everything the harness cannot reach, the way to execute production physics is still a desktop session:

```powershell
cd build-ogre14\bin
.\Trussline.exe -terrain simple2.terrn2 -truck b6b0UID-semi.truck -enter
```

That reaches `sim_state=1`, spawns the Daf Semi and runs live physics; stop it when you have enough. The log is **not** in `Documents\My Games` — this build is portable, so it writes `build-ogre14\bin\config\logs\RoR.log`. Look for `===== TERRAIN LOADING DONE`, `sim_state:  "1"` and `===== DONE LOADING VEHICLE`, and note the pre-existing benign `raceTimes.asdata` lookup failure before spawn. The vehicle receives no input this way, so paths that need driving, breakage, or hook toggles stay unexercised — say so rather than implying full coverage. V-55 used exactly this run.

**Capturing real vehicle data for the harness (V-57).** Set `diag_export_actor_scene` to a path prefix in the config file, then spawn. Note the config file is at `build-ogre14\bin\config\config\RoR.cfg` — `sys_config_dir` nests a second `config` inside the portable user directory, and putting the file one level up silently does nothing:

```powershell
Add-Content 'build-ogre14\bin\config\config\RoR.cfg' 'diag_export_actor_scene=scenes/daf'
```

Every spawned actor then writes `<prefix>-<filename>-<instance id>.tlscene` relative to the working directory, and logs its node/beam/wheel counts. The current TLSCENE5 format is documented in [`source/main/physics/ActorSceneExport.h`](source/main/physics/ActorSceneExport.h); its node/beam/shock/hydro/wheel records match the corresponding solver C ABI descriptors field-for-field, while the independent loader also accepts TLSCENE1–4. Do **not** commit the output — it is derived from vehicle content whose licensing is the open R-21 question. Remove the CVar line afterwards so ordinary smoke runs do not write scene files.

The seed defaults to deterministic FP flags. `android/spike-b/compare-trajectories.ps1` writes binary node trajectories on MSVC and Android/Clang, pulls the Android result, and applies an explicit absolute tolerance. V-34 produced bit-identical x86 results after 2,000 substeps; V-72 produced bit-identical arm64 results after correcting the CMake FP-mode wiring so it applies to the production standalone library as well as the seed kernel. A separate `-DTL_SOLVER_FAST_MATH=ON` build measures release-mode sensitivity without treating it as a pass/fail gate. Physical-device use requires `-AllowPhysicalDevice` and an explicit serial.

## 8. Re-encoding OGRE mesh assets

Never convert `.mesh` or `.skeleton` files by hand. The Phase 3 pipeline uses the host-side tools from the pinned OGRE 14.5.2 package and writes a hash manifest alongside the converted tree:

```powershell
powershell -File tools/assets/reencode-ogre-assets.ps1 `
  -InputPath resources/meshes `
  -OutputDirectory build/assets-ogre14/meshes
```

The script finds the Conan-cached tools automatically. On another host, pass `-OgreToolsDirectory` or set `TRUSSLINE_OGRE_TOOLS`. The output directory must be outside the input tree; generated files replace earlier generated files only after a complete staged conversion. Commit transformed assets only with their `reencode-manifest.json` and the script invocation that produced them.

## 9. Building ASTC and ETC2 texture flavors

Bootstrap the pinned, host-only encoders once, then run the texture pipeline:

```powershell
powershell -File tools/assets/bootstrap-texture-tools.ps1
python -m pip install -r tools/assets/texture-pipeline-requirements.txt
python tools/assets/convert-textures.py content/simple2-terrain build/textures/simple2
```

The output has parallel `astc/` and `etc2/` trees and a `texture-manifest.json`. Defaults are ASTC 6×6 at medium quality and ETC2 effort 60. Every source receives a complete chain through 1×1; KTX dimensions, format, payload bounds and mip count are checked before an artifact is accepted. Normal maps whose names contain `normal` or `nrm` are renormalized while their alpha channel is preserved. Use `--normal-pattern` when an asset follows another naming convention.

Large conversions may be filtered and resumed. `--include-pattern` is a regular expression over source-relative paths; `--resume` validates dimensions, mip count and format before reusing each existing ASTC/ETC2 pair. The staging manifest, rather than whichever `.ktx` files happen to remain in the output directory, is authoritative, so changing a filter cannot accidentally package stale siblings.

Compose the Android-only payload without rewriting desktop archives:

```powershell
powershell -File tools/assets/stage-android-textures.ps1 `
  -SourceRoot build-ogre14/bin `
  -CompressedRoot build/texcomp-final `
  -OutputRoot build/android-data-final

powershell -File tools/assets/audit-texture-budget.ps1 `
  -ContentDirectory build/android-data-final `
  -AndroidActual -PreferKtxSiblings -Tier entry
```

The stage keeps every authored lookup/fallback file and adds each manifest-listed ASTC sibling in the same resource/content group. OGRE's pinned Android patches prefer that sibling only inside the group owning the authored name; this preserves mod isolation. On the Redmi/Mali-G52, the four `simple2-{asphalt,gravel}_{diffusespecular,normalheight}.dds` terrain layers must remain authored: their all-zero DXT5 alpha produces black or corrupt RGB when sampled as ASTC on this path, and changing alpha would alter specular/height semantics. The verified final payload therefore has 505 ASTC siblings and 10 authored-only textures, with a modeled 60.1 MiB Android GPU footprint.

Build that payload against the pinned arm64 superbuild explicitly on Windows:

```powershell
cd android/app
.\gradlew.bat app:assembleDebug `
  -PtrusslineDeps="..\superbuild\build-arm64-v8a\out" `
  -PtrusslineDataRoot="..\..\build\android-data-final"
```

Encoder binaries live under gitignored `tools/.cache/` and are never packaged in the app. Pins, hashes and GPL-compatible licenses are recorded in `tools/assets/THIRD-PARTY.md`. The current APK selects the ASTC tree; the parallel ETC2 output is retained for the fallback flavor. The pipeline deliberately does not rewrite source materials in place.

## 10. Auditing the GPLv3 base-content material graph

After the content ZIPs have been staged under `build-ogre14/bin/content`, run:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass `
  -File tools/assets/audit-base-materials.ps1
```

The command audits the exact three-archive GPLv3 pool and its directly selected shared wheel, prop and Sandstorm-sky dependencies. It pins metadata-independent logical archive hashes and the four shared prop-mesh hashes, reads the OGRE submesh material names, resolves local/shared materials and textures, and rejects content-carried shaders, Cg, meshes or skeletons. It also fails if Caelum becomes active or the reviewed single-water-map boundary changes. See [`MATERIAL-AUDIT.md`](MATERIAL-AUDIT.md) for the complete V-88 inventory and the two replacement-bound exceptions.

Do not update a pinned hash merely to make the script pass. Inspect the changed entries or mesh, extend the audit if its dependency graph changed, update `MATERIAL-AUDIT.md`, and record the new evidence in `DECISIONS.md`. The current content pool does not declare `managedmaterials`; its vehicle pixels use fixed-function materials translated by RTSS. Use `android/tests/nicemetal-resource-RoR.cfg` only for the separate nicemetal-template regression.
