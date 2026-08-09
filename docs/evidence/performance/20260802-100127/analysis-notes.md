# Analysis notes — 20260802-100127 (V-100, rejected terrain light-count fix)

## What this capture is

A **negative result**, kept deliberately. It measures the candidate root fix
for the V-99 terrain darkening: raising OGRE's terrain shader light count from
its hard-coded 1 (`TerrainMaterialGeneratorA` constructor) to 8, via the public
`getMainRenderState()->setLightCount()`.

Same repeatable preset as the V-97 baseline (`vehicle-performance-RoR.cfg`:
Simple2 + Daf, scripted auto-drive, no screenshot, no orbit, no overlay), same
device, so the two are directly comparable.

## Result — the fix works visually and fails on cost

| | V-97 baseline (1 light) | V-100 (8 lights) |
|---|---|---|
| Effective rate | **29.961 fps** | **22.337 fps** |
| Frame p50 / p95 | 33.201 / 34.270 ms | **42.746 / 53.875 ms** |
| RenderOneFrame p50 / p95 | 29.669 / 30.783 ms | **38.947 / 45.511 ms** |
| Frames flagged `Display HAL` | 2 of 601 | **164 of 447** |
| PhysicsSync p95 | 0.010 ms | 0.011 ms |

Render time is up ~31% and the run sits well under the 30 fps target. Physics
synchronization is unchanged and still negligible — this is purely GPU/shader
cost from the wider per-pixel lighting loop, paid on every terrain fragment
regardless of how many lights actually exist.

## Why the approach was rejected outright

Beyond the cost, it does not scale. On-device A/B showed the darkening is
triggered by *scene lights exceeding the shader's slot count*:

- light count 2 → still darkens (terrain 92.2 ↔ 128.1 under lamp toggle)
- light count 8 → flat (128.1 / 128.1 / 128.1), lamps still toggling
  (rear-lamp region diff is red-dominant 5.05 R vs 1.16 G / 1.95 B, while
  bare terrain is 2.7 neutral and sky 0.18)

Every additional lamp on every spawned vehicle raises the required count, so no
fixed value is safe — and each increment costs render time. The experiment was
reverted; `TerrainGeometryManager.cpp` carries a comment at the call site so
the measurement is not repeated blind.

## Still undiagnosed

Why exceeding the slot count scales the *entire* terrain lighting result by a
uniform ×0.70 (rather than simply ignoring the extra lights) is not explained
by this work. That is the question the next investigation should start from,
inside the OGRE terrain shader's per-light handling — not app-side knobs.
