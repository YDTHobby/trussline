# Trussline continuation prompt — after V-97

Copy everything below the divider into the next Codex task.

---

You are continuing the Trussline native Android port in:

`C:\Users\nico1\Desktop\Rigs Port\trussline`

Work autonomously until the current phase is genuinely complete or a non-deferrable human action is required. If a check needs human judgment but can be deferred, record it clearly in the appropriate document and continue with safe AI work. Do not start Phase 5 while Phase 4's exit criteria remain open.

## Read first and preserve the workspace

Read these files completely, in this order, before changing anything:

1. `AGENTS.md`
2. `ROADMAP.md`
3. `DECISIONS.md`
4. `HANDOFF.md`
5. `BUILDING-ANDROID.md`
6. `RISKS.md` when a risk or gate is touched

The worktree is intentionally very dirty and contains the accumulated port. Existing modifications and untracked files belong to the project owner. Do not reset, discard, overwrite, bulk-format, or broadly normalize them. No commit was requested or created in the preceding task. Use `apply_patch` for edits and keep changes narrowly scoped.

Hard constraints from `AGENTS.md` remain binding:

- GPLv3 everywhere; check and record every dependency license.
- Never ship community mod content without explicit redistribution permission.
- Shipping target is arm64-v8a + Vulkan only. x86_64 is emulator-development only. No GLES shipping path and no Cg workaround, shim, or linkage.
- Do not alter the 0.0005 s fixed node/beam timestep, symplectic Euler integration, force order, or physics semantics.
- The solver remains behind its C-style, OGRE-free API boundary.
- Desktop must stay green.
- Keep Android/platform divergence behind the existing abstraction layers.
- Use Trussline branding on fork-facing surfaces; upstream naming is attribution only.
- Do not start multiplayer before Phase 7 or mod support before Phase 8.

## Current project/device state

The reference phone is a USB-connected Xiaomi `23106RN0DA` / Redmi 13C-class device:

- ADB serial: `XSPJKJYX9DR4MBYD`
- Android 13 / API 33
- arm64-v8a
- MediaTek MT6768 / Mali-G52 class
- Vulkan 1.1.177
- 1600x720 landscape display
- CPUs 0-5 are the low-capacity tier; CPUs 6-7 are the high-capacity tier

Last verified device state:

- Trussline is force-stopped.
- `android/tests/pssm-resource-RoR.cfg` is installed in the app's private config directory.
- Host and device config SHA-256 both equal `ec40890074b5c56e0445391d33477165da1e3b1049e193be286d919a70628e6c`.
- `files/session-restore.pending` is absent.
- No app PID remained after force-stop.

Re-check this state rather than assuming the phone remained connected or untouched. When both phone and emulator exist, always pass the explicit Redmi serial. Emulator results cannot be Gate 1, performance, thermal, or driver evidence.

The final verified build results from the preceding task were:

- Desktop `RoR` target: green.
- Host solver/boundary CTest: 16/16 passed.
- arm64 debug APK: green, 134,120,990 bytes.
- APK path: `android/app/app/build/outputs/apk/debug/app-debug.apk`
- APK SHA-256: `bf3041426877ede683b474314717a119139a0efa3290bf6c6efe6d3c1bd1ed57`
- `android/tests/capture-performance.ps1`: PowerShell parser clean.
- `android/tests/performance-summary.sql`: successfully reproduced the recorded trace result with the official Perfetto trace processor.

The final APK was rebuilt after the diagnostic run; it was not reinstalled after the phone was restored because the post-capture source changes were documentation-only. Install it before any new hardware test if the artifact or installed package has changed.

## What has been completed

### Landscape/pre-rotation defect — V-84

The human-reported portrait/stretched vehicle view is fixed and human-accepted. The Android surface was already landscape; the defect was an OGRE Vulkan projection cache populated under an RTT context. The pinned superbuild patch now invalidates the target-specific projection after the actual render target is selected. Menu, character, terrain, vehicle, RTT transitions, four orbit angles, and Home/resume remain upright and normally proportioned. Do not add another manifest rotation or global quarter-turn; that would regress the accepted fix.

Relevant patch: `android/superbuild/ogre-vulkan-prerotation-patch.cmake`.

### Phase 4 implementation — V-89 through V-95

- V-89: explicit 1,000-physics-step post-speed ceiling; normal 0.0005 s scheduling is unchanged below the ceiling.
- V-90: default-on asynchronous physics now follows join -> snapshot -> launch -> buffered render. Mutable regular-frame render readers were buffered or moved before launch. Active-vehicle surface loss joins physics before waiting for a new native window.
- V-91: background process-death recovery uses `autosave.sav` plus a private one-shot marker; same-process resumes consume the marker without cold restoration loops.
- V-92: physics worker is named `TrussPhysics`, is affinity-limited to the highest allowed CPU-capacity tier, registers the thermal listener, and capability-gates ADPF. This Redmi rejects ADPF session creation, which is a valid unsupported-device result, not integration success.
- V-93: temporary GameActivity controller/keyboard driving reaches the production input, engine, steering hydro, wheel and solver paths. OIS remains absent on Android.
- V-94: existing OpenAL Soft mixing routes through pinned Oboe 1.10.0 to the Redmi's shared low-latency AAudio path. Objective routing is proven; audible quality is not.
- V-95: production follow camera, gauge HUD, numeric vehicle Stats panel, keyboard `T`, and controller-Y toggle work on the moving vehicle.

### Renderer-owned Swappy frame pacing — V-96

AndroidX Games Frame Pacing 2.0.0 is pinned and linked through Prefab. Swappy owns OGRE's actual Vulkan device/swapchain/acquire/present/destroy boundary rather than sleeping the outer game loop.

Key implementation:

- `android/app/app/build.gradle`
- `source/main/CMakeLists.txt`
- `source/main/system/AndroidFramePacing.h`
- `source/main/system/AndroidFramePacing.cpp`
- `android/superbuild/ogre-vulkan-swappy-patch.cmake`
- `android/superbuild/CMakeLists.txt`
- `DEPENDENCIES.md`

The adapter asks for required Vulkan extensions before device creation, registers the real present queue family, attaches JNI on the render thread, initializes/destroys each swapchain, records frame starts, routes presentation through `SwappyVk_queuePresent`, and retains a direct-present fallback for a bare CMake build. The target interval is explicitly 33,333,333 ns. Redmi logs proved routing and clean same-PID reinitialization when the display refresh changed between 60 and 90 Hz. `VK_GOOGLE_display_timing` is available. No physics type or Android type crosses the solver boundary.

### Measurement harness and bounded result — V-97

The AI-preparable measurement harness is complete:

- `source/main/system/AndroidMain.h/.cpp`: Android ATrace scopes and GameActivity `F` pulse.
- `source/main/main.cpp`: `Trussline.Frame`, `.PhysicsSync`, `.SimSnapshot`, `.PhysicsLaunch`, `.SceneAndGui`, and `.RenderOneFrame` trace slices.
- `source/main/gui/panels/GUI_SimPerfStats.h/.cpp`: 240-frame current/average/p95/max graph, over-budget count, 0-66.67 ms scale, 33.33 ms target line.
- `source/main/utils/InputEngine.cpp`: routes the Android F pulse to `EV_COMMON_TOGGLE_STATS`.
- `source/main/system/AndroidFramePacing.cpp`: debug-only 300-sample Swappy CPU/GPU timing and histogram logs; release instrumentation is disabled with `NDEBUG` while Swappy presentation remains active.
- `android/tests/vehicle-performance-RoR.cfg`: clean moving-Daf profile with no screenshot and no camera orbit.
- `android/tests/capture-performance.ps1`: rejects emulators; captures Perfetto, thread state, thermal state, displays, Swappy logs, gfxinfo, metadata and trace hash; optionally toggles/restores the overlay.
- `android/tests/performance-summary.sql`: reproducible ATrace percentiles, SurfaceFlinger rate/jank, surface-layer inventory and physics CPU residency.

The clean evidence is in `docs/evidence/performance/20260802-015439`.

- Trace SHA-256: `91ef85528d0495056c92576d45e920d36d8284654def2881a8cbd00f5af4211d`
- 598 marked frames.
- Frame p50/p95/p99/max: 33.201 / 34.270 / 37.203 / 106.113 ms.
- Render p50/p95: 29.669 / 30.783 ms.
- Scene+GUI p50/p95: 2.281 / 2.624 ms.
- Snapshot p95: 0.193 ms.
- Physics launch p95: 0.327 ms.
- Physics synchronization p50/p95/max: 0.008 / 0.010 / 0.049 ms.
- SurfaceFlinger: 601 frames, 33.377 ms mean interval, 29.961 effective fps.
- Frame-timeline classifications: 577 `None`, 22 `Prediction Error`, 2 `Display HAL`.
- `TrussPhysics` runtime: CPU6 4,741.598 ms; CPU7 4,019.769 ms; no efficiency-core residency.
- Settled Swappy window: CPU average/max 10.590 / 88.281 ms; GPU average/max 19.363 / 34.545 ms.
- CPU/GPU temperature: 48.2 -> 49.1 C.
- Skin temperature: 37.870 -> 38.096 C.
- Thermal status: `none` during the bounded sample.

Interpret this narrowly: the clean bounded moving-vehicle run meets the 30 fps target and shows rendering/GPU work dominates. Render-thread waiting for physics is negligible. This evidence does not justify synchronization changes, NEON work, intra-actor parallelism, powertrain-rate changes, physics LOD, timestep changes, or any numerical-semantic change now.

Do not use these contaminated captures as performance claims:

- `docs/evidence/performance/20260802-014353`: validates the visible overlay but includes the smoke profile's screenshot/orbit stalls.
- `docs/evidence/performance/20260802-015251`: validates ATrace markers but still includes the contaminated smoke profile.

Only `20260802-015439` is the clean bounded V-97 sample.

## What needs doing next

Phase 4 is blocked on human-quality evidence, not on another speculative optimization. Do not tune physics simply because optimization items exist in the roadmap. The clean trace says those are not the current constraint.

The next valid work is:

1. Prepare and support the human 20-30 minute representative driving/endurance run on the Redmi.
2. Analyze and document the resulting post-throttle evidence without softening the pre-committed threshold.
3. Complete or explicitly defer the remaining human verification below.
4. Close Phase 4 only when all three exit criteria in `ROADMAP.md` are genuinely satisfied.
5. Start Phase 5 touch/controller UX only after Phase 4 is closed by the project owner.

For a human-controlled endurance run, use `android/tests/vehicle-input-RoR.cfg`, not the automated 60-second performance preset. Deploy without launching, then start the activity:

```powershell
powershell -File android/deploy-android.ps1 -SkipApk -SkipContent `
  -Serial XSPJKJYX9DR4MBYD -Config android/tests/vehicle-input-RoR.cfg

adb -s XSPJKJYX9DR4MBYD shell am start -W `
  -n org.trussline.game/org.trussline.game.TrusslineActivity
```

Wait for Simple2 and the Daf to finish loading. Run the capture in a separate PowerShell terminal while the human drives with a physical controller:

```powershell
powershell -File android/tests/capture-performance.ps1 `
  -Serial XSPJKJYX9DR4MBYD -DurationSeconds 1200
```

Use 1800 seconds for the full 30-minute endpoint. The script's 64 MB Perfetto buffer may retain primarily the tail of a long trace; that tail is useful because the post-throttle steady state is the target. If full-session chronology matters, take separate clean 60-second traces near the start and near the end in addition to the long before/after thermal record. Do not use `-ShowOverlay` for the authoritative trace; validate the graph separately so overlay cost cannot affect the result.

Record at minimum:

- Device model/serial, Android build and Vulkan driver.
- Ambient conditions.
- Battery percentage, charging/USB state and display refresh/brightness.
- Exact terrain, vehicle, graphics profile, audio route and controller.
- Whether the vehicle was actively driven for the whole session.
- Beginning and post-throttle frame-time distributions and effective fps.
- Thermal status transitions and before/after temperature sensors.
- Swappy CPU/GPU timing windows and pacing histograms.
- `TrussPhysics` CPU residency and any affinity migration.
- Fatal/Vulkan/present errors, audio glitches/xruns, lifecycle events, and visible artifacts.

Analyze the trace with the official Perfetto trace processor:

```powershell
python <path-to-trace_processor.py> query `
  -f android/tests/performance-summary.sql `
  docs/evidence/performance/<stamp>/trussline-<stamp>.perfetto-trace
```

Verify `surface_layer_inventory` before trusting the SurfaceFlinger result. On this Redmi, Trussline actual-frame rows are reported under `/system/bin/surfaceflinger` with `layer_name IS NULL`; that filter is device-specific.

After every hardware test, restore the ordinary profile and leave the phone clean:

```powershell
powershell -File android/deploy-android.ps1 -SkipApk -SkipContent `
  -Serial XSPJKJYX9DR4MBYD -Config android/tests/pssm-resource-RoR.cfg

adb -s XSPJKJYX9DR4MBYD shell am force-stop org.trussline.game
```

Then verify the on-device config hash, confirm `pidof org.trussline.game` is empty, and confirm `files/session-restore.pending` is absent. Expected PSSM config SHA-256 is `ec40890074b5c56e0445391d33477165da1e3b1049e193be286d919a70628e6c`.

## Human verification still required

These results cannot be inferred from logs or short automated runs. Prepare the experiment and ask the human to observe/decide:

1. **Thermal endurance and sustained performance:** actively drive for 20-30 minutes and judge the post-throttle steady state. The 20-second V-97 result is not sufficient.
2. **Physical controller axes and control feel:** verify left stick, triggers, deadzone, direction, range, ignition/starter/parking toggles, reconnect behavior and subjective drivability. Temporary controls exist; enumeration/remapping and touch UI do not.
3. **Audio listening and routes:** listen to powered engine layers through phone speaker and representative wired/Bluetooth output; check transitions, glitches, Home/resume, route changes and subjective latency. `XRunCount: 0` at stream creation is not audible-quality evidence.
4. **Thread/race certification:** perform a human sim->render writer/reader review and run desktop TSAN. The current Windows host cannot do this: registered WSL Ubuntu has lost its `ext4.vhdx`, while NDK 27 TSAN crashes before test code on both the arm64 Redmi and x86_64 emulator. Those are infrastructure failures, not a TSAN pass.
5. **Lifecycle torture:** repeated rotation, rapid Home/resume while driving, backgrounding mid-drive, low-memory/background process kills, and recovery. Existing bounded lifecycle/process-death tests pass, but torture breadth is still open.
6. **ADPF supporting-device evidence:** this Redmi rejects hint-session creation. Verify successful work-duration reports only on a device that accepts the session; do not call the Redmi integration active.
7. **Physics numerical tolerance review:** V-72 proved strict-mode cross-architecture equality for the extracted production-loop scope and measured release-mode divergence, but a human must approve invariants/tolerances and judge stability before the remaining Spike B correctness item closes.
8. **Gate 1/formal phase call:** `DECISIONS.md` records the early native-path PASS, while `ROADMAP.md`/`HANDOFF.md` still keep formal closure dependent on representative sustained evidence and human numerical review. Do not silently reconcile or close that wording; present the new evidence to the project owner for the gate/phase call.

Open project-owner decisions outside the immediate run also remain: content licensing/funding (R-21), Android curl/TLS backend (R-24), and later distribution/content strategy. Do not make those architectural calls implicitly.

## Verification commands after any code change

Desktop build from the VS environment:

```powershell
$buildCmd = '"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 && cmake --build build-ogre14 --target RoR --parallel 8'
cmd.exe /d /s /c $buildCmd
```

Host solver/boundary suite:

```powershell
ctest --test-dir build-solver-msvc -C Release --output-on-failure
```

Incremental shipping-ABI APK build when dependencies did not change:

```powershell
powershell -File android/build-android.ps1 -Abi arm64-v8a -SkipDeps
```

If any OGRE/Swappy/pre-rotation/lifecycle superbuild patch changes, do not use `-SkipDeps`; rebuild the arm64 dependency tree so the APK cannot silently link stale OGRE archives.

Update `ROADMAP.md`, `DECISIONS.md`, `HANDOFF.md`, `BUILDING-ANDROID.md`, `RISKS.md`, and the device/evidence records whenever their stated reality changes. Never invent performance figures; record `unmeasured` until a physical-device measurement exists.
