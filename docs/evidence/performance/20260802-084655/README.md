# Trussline performance capture

- Device serial: XSPJKJYX9DR4MBYD
- PID at start: 20316
- Duration: 60 seconds
- Trace: trussline-20260802-084655.perfetto-trace
- SHA-256: bfa5758220aa58783f024c0e9fae285a7232f3d0cdf087f8fb0ff80f45866d06
- Open the trace in https://ui.perfetto.dev.
- Inspect `TrussPhysics` CPU residency, CPU frequency/idle, SurfaceFlinger frame timeline, and thermal tracks.
- Run the copied `performance-summary.sql` with the official Perfetto trace processor; verify its surface-layer inventory before accepting the Redmi-specific NULL-layer frame filter.
- Compare `swappy.logcat.txt` histograms with the in-game 33.33 ms frame-time line.
- This bounded diagnostic is not the Phase 4 sustained thermal or human control-feel result.
