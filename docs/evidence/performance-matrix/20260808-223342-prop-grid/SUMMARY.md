# V-184 deterministic prop-density and culling probe

Physical device: Redmi `23106RN0DA` (`XSPJKJYX9DR4MBYD`), Mali-G52-class
Vulkan stack, native 1600x720 output. The Perfetto sample is eight seconds
after a twenty-second settle; it is not thermal-soak evidence.

## Workload

`tools/assets/generate-performance-relief.py` emits the test-only
`trussline-performance-prop-grid.zip` at SHA-256
`019ab65a7e32077b0d6881025447523292cd336ea2be5a279ec8caf3bced25f4`.
It contains a flat 2048x2048 m terrain and 268 deterministic instances of the
GPL base `bigsign_empty` ODEF/mesh. That object is render-only: it has no
collision box, event, light, particle system or animation. Every instance has
a 550 m rendering-distance cutoff, and the central 180 m spawn/drive circle is
empty. The archive is excluded from the shipping content manifest.

## Result

| Effective fps | Frame p50 | Frame p95 | Frame p99 | Frame max |
|---:|---:|---:|---:|---:|
| 29.999 | 33.318 ms | 33.959 ms | 34.751 ms | 35.424 ms |

Steady pass-grouped probes reported 17,916-17,948 triangles and 125-126
batches. The retained V-157 Daf reference was 88 batches, so this moderate
authored density adds only about 38 visible submissions after frustum/distance
culling. Swappy measured CPU average/max **9.948/15.049 ms** and GPU
average/max **17.602/19.874 ms**, leaving meaningful reserve under the paced
30 fps frame. The trace at `low-prop-grid/20260808-223412` has SHA-256
`d172f03a2536673796d58528b4de9fb3f0d00cba0153da6d8bc3f89ca9d335c7`.

The generated config differs from canonical LOW only by the diagnostic terrain
selector and `diag_overdraw_stats=true`. Terrain and vehicle load completed,
the sign mesh and texture loaded, the process survived, thermal status stayed
0, and the capture log has zero fatal/Vulkan/assertion matches or object-load
errors.

## Decision and limits

Do not prioritize prop instancing, atlasing or another solids-sort change from
this evidence. Submission count rose, but neither CPU nor GPU time approached
the frame budget. Re-open when real rights-cleared production content adds
material diversity, vegetation/traffic, or a substantially higher visible
batch count.

This is a culling/submission stress case, not production art: every prop is the
same simple sign, the terrain is flat, and collision, vegetation and terrain
material diversity are deliberately excluded. Distinct-GPU validation remains
deferred and unchanged.
