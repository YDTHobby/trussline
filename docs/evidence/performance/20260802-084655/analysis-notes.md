# Analysis notes — 20260802-084655 (V-98, human-driven 60 s sample)

## What this capture is

The first **human-driven, physical-controller** bounded performance sample:
Simple2 + Daf via `android/tests/vehicle-input-RoR.cfg` (no auto-drive, no
screenshot, no orbit, no overlay), app PID 20316, driven live with an external
controller (`KEYBOARD | GAMEPAD | JOYSTICK` classes, Android controller #0).
The project owner curtailed the planned 20–30 minute endurance session to this
60-second capture. **It is therefore NOT the Phase 4 post-throttle endurance
evidence; that exit criterion remains open.**

## Conditions

- Device: Xiaomi 23106RN0DA, serial XSPJKJYX9DR4MBYD, Android 13
  (`V14.0.6.0.TGPMIXN`), Vulkan 1.1.177.
- Battery 100%, USB-powered (charging over the ADB cable) throughout.
- Brightness 39/255; display active mode 90 Hz at launch (Swappy target
  remains the explicit 33.333 ms).
- Pre-launch idle temperatures: CPU/GPU 31.1 °C, skin 27.9 °C, battery
  26.1 °C, thermal status `none`.
- At capture start (after load + drive begin): CPU/GPU 38.9 °C, skin 31.9 °C.
- At capture end: CPU/GPU 47.2 °C, skin 35.3 °C, battery 28.1 °C, thermal
  status still `none` (0).
- Ambient temperature: ~22 °C (reported by the driver).
- Driver verdict: controls "good" overall — steering/throttle/brake drivable.
  One defect reported: the screen visibly darkened while holding the brake
  (left trigger) and while the vehicle was stopped — consistent with the
  Android inactivity dim, since a held-constant trigger and a stationary
  stick generate no new input events (tracked separately; not a render
  defect in the trace).
- A `MiuiVolumeDialogImpl` layer (53 frames) shows the volume rocker was used
  mid-run; StatusBar drew 4 frames. Both are ordinary system-UI overlays.

## Ring-buffer wrap and PID-anchored frame timeline

Perfetto wrote 66,971,256 bytes against the script's fixed 64 MB ring buffer,
so the trace retains only the **32.369 s tail** of the 60 s window (877
`Trussline.Frame` marks). The wrap also discarded the initial process-tree
scan, leaving `process.name` NULL — the summary SQL's
`p.name GLOB '*surfaceflinger'` filter therefore matched nothing. The
`performance-summary.csv` here was regenerated with the identical queries
anchored on **pid 991 instead of the process name** (verified live during the
session: `adb shell pidof surfaceflinger` → 991); see
`analyze_frames_by_pid.py`. The device-specific NULL-layer-name pattern from
V-97 holds: all 919 application frame rows sit under SurfaceFlinger with
`layer_name IS NULL`.

## Result (retained 32.369 s window)

- Frame p50/p95/p99/max: 36.805 / 44.855 / 49.807 / 82.842 ms.
- Render p50/p95: 29.607 / 36.467 ms; Scene+GUI p50/p95: 4.469 / 6.197 ms.
- Snapshot p95 0.547 ms; launch p95 0.665 ms; physics sync p50/p95/max
  0.011 / 0.018 / 0.244 ms.
- SurfaceFlinger: 919 frames, 35.193 ms mean interval, **28.415 effective
  fps**; jank classification 850 `None`, 38 `Prediction Error`,
  25 `Unknown Jank`, 6 `Display HAL`.
- `TrussPhysics` residency: CPU6 3,608.416 ms + CPU7 10,256.120 ms
  (≈ 42.8% of one core), zero efficiency-core residency.
- Swappy 300-sample windows while driving: CPU avg 31.5–34.9 ms
  (max 41.9–74.0 ms), GPU avg 19.1–22.2 ms (max 23.3–50.3 ms).

## Interpretation limits

Human driving is measurably heavier than the V-97 scripted auto-drive
(28.415 vs 29.961 fps; frame p50 36.805 vs 33.201 ms; Scene+GUI p50 roughly
doubled at 4.469 vs 2.281 ms — live input/camera work happens in that stage).
Rendering/GPU work still dominates and the render thread's wait on physics is
still negligible, so this sample, like V-97, justifies no synchronization,
NEON, or physics-semantic change. It is a bounded beginning-of-session sample
under charging conditions with thermal status `none` throughout — not a
post-throttle steady state, not a control-feel sign-off, and not an audio
listening result.
