# Analysis notes — 20260803-074421 (V-122, 30-minute mixed-control endurance)

## Conditions and workload

The Xiaomi 23106RN0DA reference phone was USB-powered at 100% battery. The
session loaded Simple2 plus the Daf Semi with the Android-safe rendering
preset. The first 120 seconds were reserved for a physical-controller test;
the existing production-path diagnostic then supplied 1,680 seconds of
throttle, alternating steering and braking. PID 9096 survived the complete
1,800-second capture.

The owner reported that the camera was extremely zoomed out. The temporary
Android controller seam does not yet expose right-stick camera input, zoom,
camera reset/change, clutch, gears, remapping, or the broader command set.
Driving input stopped exactly when the configured 120-second manual window
ended, because the scripted driver intentionally took ownership then. This is
therefore a thermal-endurance pass and a control-usability failure, not a
complete gamepad sign-off.

## Full-session evidence

- The manual-to-scripted transition logged at 07:46:16.542. Script braking
  reached 0.003 m/s wheel speed at 08:14:18.547.
- Thermal status stayed `none` (0). The live thermal-service readings moved
  CPU/GPU 49.4→43.9 C, skin 29.309→32.203 C, battery 23.1→26.7 C, and power
  amplifier 25.438→29.156 C. The higher values printed earlier in each dump
  are cached maxima, not the endpoint readings.
- `session.logcat.txt` contains no fatal exception, ANR, Vulkan error or
  suboptimal-present, assertion, SIGSEGV, or SIGABRT match.
- The scripted 24-second steering cycle was not spatially closed. It kept the
  vehicle upright on the flat surface and continuously loaded the powered
  vehicle path, but accumulated 2,518.584 m displacement. Tighten the route
  before using it for repeatable scene-position comparisons.

## Retained Perfetto tail

The 67,015,488-byte trace wrapped its 64 MB ring buffer and retains only the
final 41.322 seconds. It contains 1,235 complete `Trussline.Frame` markers over
41.132 seconds: p50/p95/p99/max 33.251/34.707/35.703/38.030 ms. Render p50/p95
is 27.027/31.234 ms; Scene+GUI p50/p95 is 3.777/5.966 ms; physics launch
p50/p95/max is 0.465/0.590/1.022 ms; physics sync p50/p95/max is
0.008/0.010/0.162 ms.

Ring-buffer wrap also discarded SurfaceFlinger's process name. Live device
inspection identified it as PID 991, matching V-98. Its null-layer timeline
contains 1,246 frames at a 33.146 ms mean interval, or 30.170 effective fps:
1,213 `None`, 31 `Prediction Error`, and 2 `Display HAL`. `TrussPhysics`
residency is restricted to CPU6 (7,829.244 ms) and CPU7 (11,324.769 ms), with
no efficiency-core residency.

## Interpretation

This closes the first 30-minute thermal-endurance run for the exact low-quality
Simple2/Daf preset on one entry-tier Mali device: the process survived, Android
reported no thermal throttling, and the post-run trace tail remained at the
30 fps target. It does not establish device breadth, higher-quality thermal
headroom, ADPF success on a supporting device, audio quality, controller
completeness/feel, camera usability, lifecycle torture, or race freedom.
