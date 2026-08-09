# V-181 cached auxiliary shadows — HIGH gate capture

Physical device: Redmi `23106RN0DA`, Mali-G52 MC2, native 1600x720. Workload: HIGH, Simple2, one entered/auto-driven Daf, two PSSM cascades, live full-size mirrors at 20 Hz, one reflection-cubemap face every two frames, particles/skidmarks/tonemapping retained.

This is an eight-second bounded capture after a twenty-second warm-up, not a thermal soak.

| Metric | Result |
|---|---:|
| Effective rate | 30.148 fps |
| Frame p50 / p95 / p99 / max | 33.279 / 34.240 / 34.940 / 36.452 ms |
| Scene-and-GUI p95 / p99 / max | 10.161 / 10.520 / 10.592 ms |
| Main render p95 / p99 / max | 26.193 / 26.639 / 27.794 ms |
| Vehicle-camera RTT p50 / p95 / max | 5.362 / 5.962 / 6.713 ms |
| Cubemap-face worst max | 1.972 ms |
| Physics-sync p95 / max | 0.012 / 0.043 ms |

The app and SurfaceFlinger PIDs survived, thermal status remained 0, and no fatal/ANR/device-lost/assertion signature matched. Trace SHA-256: `33e66a837911627d9f8caf12a12414ff3e7bcf2720494c370c0cf5f818aea0ee`.

The combined `GATE-REPORT.json` records LOW PASS and MEDIUM PASS from the complete V-179 matrix, plus this HIGH scenario passing every local timing/config check. The overall HIGH and pre-multiplayer gates remain WAIT because both physical matrices use the same Mali-G52 family.
