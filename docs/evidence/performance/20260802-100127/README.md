# Trussline performance capture

- Device serial: 192.168.0.107:40497
- PID at start: 26824
- Duration: 20 seconds
- Trace: trussline-20260802-100127.perfetto-trace
- SHA-256: b294f00a16fd87953104dbd0675fd54ad18e9bd71c7b32acba91b5340e1df5c9
- Open the trace in https://ui.perfetto.dev.
- Inspect `TrussPhysics` CPU residency, CPU frequency/idle, SurfaceFlinger frame timeline, and thermal tracks.
- Run the copied `performance-summary.sql` with the official Perfetto trace processor; verify its surface-layer inventory before accepting the Redmi-specific NULL-layer frame filter.
- Compare `swappy.logcat.txt` histograms with the in-game 33.33 ms frame-time line.
- This bounded diagnostic is not the Phase 4 sustained thermal or human control-feel result.
