# Trussline performance capture

- Device serial: XSPJKJYX9DR4MBYD
- PID at start: 14080
- SurfaceFlinger PID at start: 1033
- Duration: 12 seconds
- Trace: trussline-20260808-212441.perfetto-trace
- SHA-256: 5c07b98954186d0d2549ed5b519a034082612670ab249e5067cc1a0157b5f87c
- Open the trace in https://ui.perfetto.dev.
- Inspect `TrussPhysics` CPU residency, CPU frequency/idle, SurfaceFlinger frame timeline, and thermal tracks.
- Run the copied `performance-summary.sql` with the official Perfetto trace processor; verify its surface-layer inventory and recorded SurfaceFlinger PID before accepting the NULL-layer frame filter.
- Compare `swappy.logcat.txt` histograms with the in-game 33.33 ms frame-time line.
- `session.logcat.txt` records the manual-to-scripted transition and any native/Java fault.
- The capture alone is not a thermal, audio, lifecycle, or control-feel verdict; record the scenario and human observations separately.
