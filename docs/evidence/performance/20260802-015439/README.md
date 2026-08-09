# Trussline performance capture

- Device serial: XSPJKJYX9DR4MBYD
- PID at start: 8873
- Duration: 20 seconds
- Trace: trussline-20260802-015439.perfetto-trace
- SHA-256: 91ef85528d0495056c92576d45e920d36d8284654def2881a8cbd00f5af4211d
- Open the trace in https://ui.perfetto.dev.
- Inspect `TrussPhysics` CPU residency, CPU frequency/idle, SurfaceFlinger frame timeline, and thermal tracks.
- Reproduce the summary with `android/tests/performance-summary.sql`; verify its SurfaceFlinger layer inventory before accepting the Redmi-specific null-layer filter.
- Compare `swappy.logcat.txt` histograms with the in-game 33.33 ms frame-time line.
- This bounded diagnostic is not the Phase 4 sustained thermal or human control-feel result.

## Reproduced bounded result (V-97)

- SurfaceFlinger: 601 frames, 33.377 ms mean interval, 29.961 fps; 577 unflagged, 22 prediction-error, 2 Display-HAL.
- `Trussline.Frame`: p50 33.201 ms, p95 34.270 ms, p99 37.203 ms, max 106.113 ms.
- `Trussline.RenderOneFrame`: p50 29.669 ms, p95 30.783 ms; `SceneAndGui`: p50 2.281 ms, p95 2.624 ms.
- `Trussline.PhysicsSync`: p50 0.008 ms, p95 0.010 ms, max 0.049 ms.
- `TrussPhysics`: CPU6 4,741.598 ms; CPU7 4,019.769 ms; no efficiency-core residency.
- Settled Swappy window: CPU avg/max 10.590/88.281 ms; GPU avg/max 19.363/34.545 ms.
- CPU/GPU 48.2→49.1 C, skin 37.870→38.096 C, thermal status `none` over 20 seconds.

Interpretation: the bounded run meets the 30 fps target; render/GPU work dominates, while waiting for physics is negligible. It does not justify physics synchronization, NEON, or intra-actor changes and does not replace the human endurance run.
