# Trussline performance capture

- Device serial: XSPJKJYX9DR4MBYD
- PID at start: 8576
- Duration: 15 seconds
- Trace: trussline-20260802-015251.perfetto-trace
- SHA-256: 9a5cc778cb82118e49c0f529b8dfc506fa5e8dde37828050610ba761b0579c0f
- Open the trace in https://ui.perfetto.dev.
- Inspect `TrussPhysics` CPU residency, CPU frequency/idle, SurfaceFlinger frame timeline, and thermal tracks.
- Compare `swappy.logcat.txt` histograms with the in-game 33.33 ms frame-time line.
- This bounded diagnostic is not the Phase 4 sustained thermal or human control-feel result.
