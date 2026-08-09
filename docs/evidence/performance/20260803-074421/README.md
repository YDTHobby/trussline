# Trussline performance capture

- Device serial: XSPJKJYX9DR4MBYD
- PID at start: 9096
- Duration: 1800 seconds
- Trace: trussline-20260803-074421.perfetto-trace
- SHA-256: 504eed29321220a6bf5092c96889b0ac97d885b0458081e1af053234595ecbc4
- APK SHA-256: f59ace484dc4ffa7a67a87744ae39d03844927c1981379dfe906a47632404647
- Test config: `android/tests/vehicle-endurance-RoR.cfg`, SHA-256 `90ebb2dfe4a3a25de6f5d2fea3eb67956e803a0afc9b00c13d87d0a133e50ece`
- Workload: 120 seconds of physical-controller access followed by 1,680 seconds of scripted powered driving.
- The scripted handoff occurred at 07:46:16.542 in surviving PID 9096 and braking completed at 08:14:18.547 with 0.003 m/s wheel speed.
- Thermal status stayed `none` (0). Live CPU/GPU moved 49.4 to 43.9 C, skin 29.309 to 32.203 C, and battery 23.1 to 26.7 C while USB-powered at 100%.
- The 64 MB Perfetto ring buffer retained the final 41.322 seconds. Its 1,235 `Trussline.Frame` markers span 41.132 seconds: p50/p95/p99/max 33.251/34.707/35.703/38.030 ms.
- The retained SurfaceFlinger timeline is anchored on live-verified PID 991 because ring-buffer wrap discarded its process name: 1,246 frames, 33.146 ms mean interval (30.170 fps), with 1,213 `None`, 31 `Prediction Error`, and 2 `Display HAL` classifications.
- `TrussPhysics` ran only on CPU6 (7,829.244 ms) and CPU7 (11,324.769 ms). Physics launch p95/max was 0.590/1.022 ms and sync p95/max was 0.010/0.162 ms.
- `session.logcat.txt` has zero fatal, ANR, Vulkan error/suboptimal, assertion, SIGSEGV, or SIGABRT matches, and `metadata.json` confirms the same PID survived all 1,800 seconds.
- Human control usability did **not** pass: the owner reported the camera was extremely zoomed out. The current temporary Android map has no right-stick camera, zoom, camera-reset/change, remapping, clutch, or gear actions. Loss of driving input at 120 seconds was the designed automation handoff, not an input crash.
- The repeated 24-second steering cycle was not spatially closed; the vehicle displaced 2,518.584 m. It remained on the flat test surface and provided continuous powered load, but the route must be tightened before using the preset for scene-repeatability comparisons.
- See `analysis-notes.md` for interpretation and limitations. Open the trace in https://ui.perfetto.dev when visual inspection is useful.
