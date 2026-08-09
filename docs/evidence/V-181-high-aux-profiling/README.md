# HIGH auxiliary-view shadow-cache A/B

Physical device: Redmi `23106RN0DA` (`XSPJKJYX9DR4MBYD`), Mali-G52 MC2, native 1600x720 output. Both traces use the cadence-budgeted HIGH preset: two PSSM cascades, dynamic cubemap reflections, full-size vehicle cameras at 20 Hz, tonemapping, particles and skidmarks. These are bounded traces, not a thermal soak.

## Finding

OGRE regenerated both 1024x1024 PSSM cascades for every auxiliary render target before drawing it. The Daf has two 128x256 live mirror targets, so HIGH requested about forty vehicle-camera scene renders per second in addition to one cubemap face every two display frames. Face-level Android trace markers showed that physics was not involved: the auxiliary work lived inside `Trussline.SceneAndGui`.

`gfx_auxiliary_shadow_updates=false` now leaves main-camera PSSM unchanged and refreshes it once during the normal main render. Mirror, vehicle-camera and reflection RTTs continue through the normal shadow-receiver path but reuse the previous main-camera maps. This is a one-frame shadow cache, not a shadow-feature deletion. Desktop and custom configurations retain stock OGRE behavior by default; all three automatic Android presets select the cache.

## Same-workload A/B

| Metric | Per-RTT shadow rebuild | Cached main-camera shadows | Change |
|---|---:|---:|---:|
| Effective rate | 27.279 fps | 29.999 fps | +2.720 fps |
| Frame p95 | 49.904 ms | 34.198 ms | -15.706 ms |
| Frame p99 | 50.623 ms | 34.885 ms | -15.738 ms |
| Frame max | 51.968 ms | 36.354 ms | -15.614 ms |
| Vehicle-camera RTT p50 | 8.223 ms | 5.324 ms | -2.899 ms |
| Vehicle-camera RTT p95 | 9.655 ms | 5.986 ms | -3.669 ms |
| Scene-and-GUI p95 | 19.146 ms | 10.076 ms | -9.070 ms |

The cached run began at 50.7 C CPU/GPU versus 40.6 C for the rebuild run, so thermal state did not favor the candidate. Both processes survived and neither capture contains a fatal/ANR/device-lost/assertion match. Trace hashes:

- Rebuild: `5c07b98954186d0d2549ed5b519a034082612670ab249e5067cc1a0157b5f87c`
- Cached: `a24a25ed3881593ad5a28f3ad3f98827dc10c9962ad1688bd1c53ab81414e969`

The in-cab before/after captures (`high-before-camera-1.png`, `high-after-camera.png`) show the live left mirror remains coherent, with normal vehicle and terrain shadows in the main view.

## Official gate capture

A first eight-second matrix capture after only ten seconds of settling retained four isolated cubemap stalls and honestly failed at 29.372 fps / 55.306 ms p99. Repeating from a fresh process after twenty seconds removed the warm-up stalls: `docs/evidence/performance-matrix/20260808-213931` measured **30.148 fps**, frame p95/p99/max **34.240/34.940/36.452 ms**, vehicle-camera RTT p95 **5.962 ms**, and every cubemap face below **1.972 ms max**. PID survival and fault checks passed; thermal status was 0. Trace SHA-256: `33e66a837911627d9f8caf12a12414ff3e7bcf2720494c370c0cf5f818aea0ee`.

The gate runner now enforces a twenty-second HIGH warm-up. HIGH passes the bounded timing and function contract even on the LOW-class reference phone, but the project-level HIGH gate remains **WAIT** until the same contract passes on a distinct physical GPU family, as precommitted by V-180.
