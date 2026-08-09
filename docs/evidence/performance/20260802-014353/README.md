# Trussline performance capture

- Device serial: XSPJKJYX9DR4MBYD
- PID at start: 7737
- Duration: 15 seconds
- Trace: trussline-20260802-014353.perfetto-trace
- SHA-256: d0373d437a41da46e1298ecddd6dd5581e53ee9dce3d4a4ece7ce480dd1cb570
- Open the trace in https://ui.perfetto.dev.
- Inspect `TrussPhysics` CPU residency, CPU frequency/idle, SurfaceFlinger frame timeline, and thermal tracks.
- Compare `swappy.logcat.txt` histograms with the in-game 33.33 ms frame-time line.
- This bounded diagnostic is not the Phase 4 sustained thermal or human control-feel result.
