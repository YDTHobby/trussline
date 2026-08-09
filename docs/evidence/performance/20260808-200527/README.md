# Trussline performance capture

- Device serial: XSPJKJYX9DR4MBYD
- PID at start: 6239
- SurfaceFlinger PID at start: 1033
- Duration: 30 seconds
- Trace: trussline-20260808-200527.perfetto-trace
- SHA-256: dba2ca685ec12ec555b673a2b9d57bb77aa396ced15a9a0d4c8bbb670b182c4e
- Open the trace in https://ui.perfetto.dev.
- Inspect `TrussPhysics` CPU residency, CPU frequency/idle, SurfaceFlinger frame timeline, and thermal tracks.
- Run the copied `performance-summary.sql` with the official Perfetto trace processor; verify its surface-layer inventory and recorded SurfaceFlinger PID before accepting the NULL-layer frame filter.
- Compare `swappy.logcat.txt` histograms with the in-game 33.33 ms frame-time line.
- `session.logcat.txt` records the manual-to-scripted transition and any native/Java fault.
- The capture alone is not a thermal, audio, lifecycle, or control-feel verdict; record the scenario and human observations separately.

## Result

This is the tail of the final native-resolution LOW preset run (Simple2 + Daf, ASTC payload, tonemapping and DRS off, 30 fps target). PID 6239 had been running continuously since 19:54:39 local and survived the capture, for just over 11 minutes total before the test was intentionally force-stopped.

- SurfaceFlinger: 903 frames, 33.259 ms mean interval, **30.067 fps** effective.
- `Trussline.Frame`: p50/p95/p99/max **33.296/34.897/35.596/37.803 ms**.
- `Trussline.PhysicsSync`: p50/p95/p99/max **0.014/0.016/0.076/0.175 ms**.
- Final three 300-frame Swappy windows: GPU averages **17.178/17.165/17.080 ms**; CPU averages **17.633/17.992/17.654 ms**.
- Thermal status remained **0**; the live sensors were CPU/GPU 39.6 C, skin 31.345 C, battery 27.8 C.
- No fatal signal, Java fatal exception, ANR, Vulkan error, assertion, or stack-corruption match occurred in the captured session log.

This is a shortened sustained check at the owner's request, not a 20-30 minute thermal-endurance claim. V-122 remains the separate 30-minute endurance result for the earlier LOW workload.
