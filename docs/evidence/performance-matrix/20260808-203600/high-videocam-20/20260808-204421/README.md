# Trussline performance capture

- Device serial: XSPJKJYX9DR4MBYD
- PID at start: 10853
- SurfaceFlinger PID at start: 1033
- Duration: 8 seconds
- Trace: trussline-20260808-204421.perfetto-trace
- SHA-256: 37737a188eb3c429a0feb4f7d1def1ec9cfaa55b388dbea1a35b255961f60d32
- Open the trace in https://ui.perfetto.dev.
- Inspect `TrussPhysics` CPU residency, CPU frequency/idle, SurfaceFlinger frame timeline, and thermal tracks.
- Run the copied `performance-summary.sql` with the official Perfetto trace processor; verify its surface-layer inventory and recorded SurfaceFlinger PID before accepting the NULL-layer frame filter.
- Compare `swappy.logcat.txt` histograms with the in-game 33.33 ms frame-time line.
- `session.logcat.txt` records the manual-to-scripted transition and any native/Java fault.
- The capture alone is not a thermal, audio, lifecycle, or control-feel verdict; record the scenario and human observations separately.
