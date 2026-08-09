# V-183 generated heavy-relief breadth and LOD A/B

Physical device: Redmi `23106RN0DA` (`XSPJKJYX9DR4MBYD`), Mali-G52-class
Vulkan stack, native 1600x720 output. Each accepted Perfetto sample is eight
seconds after a twenty-second settle. These are bounded comparative captures,
not thermal-soak evidence.

## Rights-safe workloads

`tools/assets/generate-performance-relief.py` still reproduces the original
one-layer, 8-bit relief archive byte-for-byte at SHA-256
`74305020c563af30321e04e5f56dddff27aa30abc3e27968b99aff9064e67fe8`.
It now also emits two test-only workloads from original deterministic math and
the already-audited GPLv3 Simple2 textures:

- `trussline-performance-heavy-relief.zip`: 1025x1025 16-bit height data over
  2048x2048 m / 320 m vertical range, three normal/specular material layers,
  two 512x512 blendmaps, and `MaxPixelError=1`; SHA-256
  `07d78cab36e99747f1d2468a8f3d5309a1961503bf131ad7e949fcf8728a4943`.
- `trussline-performance-shadowed-heavy-relief.zip`: the identical height
  function with two normal/specular layers and one 512x512 blendmap so the
  MEDIUM PSSM receiver remains inside the reference stack's sampler envelope.
  The final `MaxPixelError=2` archive SHA-256 is
  `b39b61075eded3ba96433999a72a09fe28f69aa0577b529b462551134ad3fe89`.

Neither archive enters the shipping content manifest. They exercise rendering
complexity, not production art quality or terrain-object density.

## Measurements

| Workload | Effective fps | Frame p50 | Frame p95 | Frame p99 | Frame max |
|---|---:|---:|---:|---:|---:|
| LOW, three layers, pixel error 1 | 30.001 | 33.333 ms | 34.080 ms | 34.896 ms | 36.328 ms |
| MEDIUM, two layers, pixel error 1 (before) | 29.246 | 33.394 ms | 35.532 ms | 70.128 ms | 94.488 ms |
| MEDIUM, two layers, pixel error 2 (after) | 30.001 | 33.295 ms | 34.317 ms | 35.080 ms | 36.777 ms |

The MEDIUM before/after changed only the terrain's pixel-error tolerance.
Swappy's CPU average stayed well below budget (14.122 -> 13.577 ms), while GPU
average/max improved from 32.017/50.396 ms to 31.607/34.970 ms. The retained
trace hashes are:

- LOW: `low-heavy-relief/20260808-221650`, trace SHA-256
  `d7e07f528d81c7c0ef8ad3fc2df6327e0a99d226aa0b1312729d1960fbb13139`.
- MEDIUM before: `medium-heavy-relief/20260808-222004`, trace SHA-256
  `3791ce1dabed12264d4a6e457a4d203a15914000165c87b58cda6b6226bf2f33`.
- MEDIUM after: `medium-heavy-relief/20260808-222303`, trace SHA-256
  `f76c6397749327407017bc3b45f225d898f67da9def8ab7a5be321643e3d8d89`.

The final LOW and MEDIUM configs differ from their canonical preset files only
by `diag_preset_terrain`. LOW completed terrain and vehicle load with three
layers and no terrain normal-mapping fallback. MEDIUM logged one PSSM cascade,
terrain tonemapping, no normal-mapping fallback, complete terrain/vehicle load,
a surviving process, thermal status 0, and zero fatal/Vulkan/assertion matches
in the capture log.

## Negative probes and limits

A four-layer LOW prototype exceeded OGRE's terrain texture-unit budget, logged
`Normal mapping disabled due to lack of texture units`, then returned
`VK_ERROR_DEVICE_LOST` on the first frame. It was rejected rather than accepted
with a silent function loss. The initial three-layer MEDIUM probe likewise lost
the device after PSSM setup; the separate two-layer shadow-compatible workload
keeps the full MEDIUM preset active. The matrix runner stops during settle on
these failures, before it creates a performance capture.

This closes a useful procedural heavy-rendering gap, but not the remaining
production-art/terrain-object breadth gap. The Samsung/Qualcomm and distinct-GPU
gate remains deferred and unchanged.
