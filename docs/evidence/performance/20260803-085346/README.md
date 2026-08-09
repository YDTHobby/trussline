# Trussline performance capture

- Device serial: XSPJKJYX9DR4MBYD
- PID at start: 12903
- SurfaceFlinger PID at start: 991
- Duration: 30 seconds
- Trace: trussline-20260803-085346.perfetto-trace
- SHA-256: 74436b002ae1d6cfafb3803957dacded8ab63e47e164d8f093be50c555079813
- Open the trace in https://ui.perfetto.dev.
- Inspect `TrussPhysics` CPU residency, CPU frequency/idle, SurfaceFlinger frame timeline, and thermal tracks.
- Run the copied `performance-summary.sql` with the official Perfetto trace processor; verify its surface-layer inventory and recorded SurfaceFlinger PID before accepting the NULL-layer frame filter.
- Compare `swappy.logcat.txt` histograms with the in-game 33.33 ms frame-time line.
- `session.logcat.txt` records the manual-to-scripted transition and any native/Java fault.
- The capture alone is not a thermal, audio, lifecycle, or control-feel verdict; record the scenario and human observations separately.
