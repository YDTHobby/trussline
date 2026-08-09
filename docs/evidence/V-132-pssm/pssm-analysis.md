# V-132 — PSSM on Android: root cause, fixes, and the remaining time-jump defect

> **Closed 2026-08-04 (V-140).** Both open items resolved — see §7d. Shadows were invisible
> because the sun's light mask doubles as the shadow-caster viewport's visibility mask and
> shared no bit with the vehicles' visibility flags; the §5 "SetTime" crash is a `size_t`
> underflow in OGRE's `resolveShadowTexture`, triggered by shadow reconfiguration rather
> than by time of day. §7-§7c below are kept as the elimination trail, including the
> hypotheses that turned out to be wrong.

Date: 2026-08-03. Device: Redmi 23106RN0DA (XSPJKJYX9DR4MBYD), Android 13, Mali-G52, Vulkan 1.1.177.

## 1. The "hang at 14%" was never a hang

With PSSM enabled, terrain load stopped at "Initializing Shadow Subsystem 14%" and the
process stayed alive. The actual failure was a **swallowed C++ exception**: the
`MSG_SIM_LOAD_TERRN_REQUESTED` handler catches it, logs ONE line, and abandons the load,
leaving the loading screen parked at 14% forever. The line was present in logcat all along:

```
[RoR|General|Error] MSG_SIM_LOAD_TERRN_REQUESTED: InvalidParametersException:
Split index out of range in PSSMShadowCameraSetup::setOptimalAdjustFactor
at .../OgreShadowCameraSetupPSSM.cpp (line 88)
```

Prior sessions scanned for fatal/ANR/SIGSEGV/shader-compile patterns but not
`[RoR|General|Error]`/`Exception`, so this presented as "no errors, load never completes".
**Fault-scan lesson recorded in HANDOFF traps.**

## 2. Root cause of THIS exception: the 2-cascade change itself (V-131 regression)

`ShadowManager::processPSSM()` called `setOptimalAdjustFactor(0/1/2)` hardcoded, written
when there were always three splits. Android's `ShadowsTextureNum = 2` sizes
`mOptimalAdjustFactors` to 2, so the third call throws (`splitIndex >= size()`,
OgreShadowCameraSetupPSSM.cpp:86). Fixed: the calls are now a loop over
`ShadowsTextureNum` (ShadowManager.cpp).

Consequence for V-131's record: the "shadow-map memory ruled out" claim is **unsafe** —
the 1024²/2-cascade retest never got past this throw, so those caps were never exercised
against the original failure. The original 3-cascade failure was never diagnosed (its log
was not error-scanned and is not archived), and that configuration is no longer reachable
on Android (all Android paths are 2 cascades ≤ 1024²).

## 3. Result after the fix

PSSM initializes in 37 ms (`RTSS PSSM enabled (2 splits, PCF 2x2)`), Simple2 loads to
`sim_state=1`, renders, and survives hands-off soak (260+ s monitored, PID stable,
top-resumed). GL memory with 2×1024² D16 shadow maps: **496,344 KB** — byte-class
identical to the V-77/V-78 no-shadows baseline (~495-497 MB), so shadow VRAM is a
non-issue at this tier. Screenshots: `pssm-terrain-loaded.png`, `pssm-daf-noon.png`.

## 4. Second defect found on the way: the procedural sky never updated (V-130 gap)

`SkyManager::UpdateSky(dt)` — the function that moves the sun, samples the palette,
drives ambient and the cloud clock — was **never called**. The per-frame hook
`GfxScene::UpdateScene` still called the no-op `DetectSkyUpdate()` stub retained "for
call-site parity" when Caelum was removed. A static noon sky is indistinguishable from a
working sky at noon, which is why V-130's screenshot evidence could not catch it. The
time-of-day slider, `gfx_sky_time_cycle`, savegame daytime restore, and cloud animation
were all inert. Fixed: `GfxScene.cpp` now calls `sky->UpdateSky(dt)`; the stub is removed.

## 5. Third defect, NEW and OPEN: abrupt time-of-day change with PSSM active → SIGSEGV

With the sky update live, moving the Settings→Time-of-day slider while PSSM shadows are
on crashes the app. Reproduced 2/2 on-device:

- Crash A (PID 21512): slider tap; SIGSEGV ~12 s later. Fault addr 0x0. Stack: main
  render → `Pass::_updateAutoParams` → `AutoParamDataSource::getTextureWorldViewProjMatrix`
  → `getTextureViewProjMatrix` → `Frustum::updateFrustum` → virtual dispatch lands in
  `~DefaultWorkQueue` code (freed-object vtable garbage) → `lock_guard` on null mutex.
  The projector pointed at freed-and-reused heap.
- Crash B (PID 21978): identical scene stable hands-off for 260+ s; then one slider tap →
  SIGSEGV **3 ms** after touch-down, same receiver path, but fault addr
  `0x3f8000003f80036d` and `x0=x19=0x3f8000003f800000` — the
  `mCurrentTextureProjector[index]` slot itself contained two 1.0f float patterns.

Interpretation: a heap object in OGRE's texture-shadow path is corrupted with float data
when the directional light jumps a large angle in one frame; the corrupted projector is
read during receiver auto-param evaluation (`texture_worldviewproj_matrix`) and dies at
variable delay. All bounds-guarded writes in `AutoParamDataSource` check out by source
audit; the scribbler is deeper (shadow camera / focused-setup math suspected — the crash
angle puts the light nearly parallel to the view axis, the classic LiSPSM degenerate
configuration).

Also noted while auditing (upstream OGRE defect, unfixed here):
`TextureShadowRenderer::destroyShadowTextures` (OgreTextureShadowRenderer.cpp:466)
destroys every shadow camera but nulls only projector slot 0 —
`setTextureProjector(NULL, 0)` — leaving slots 1+ dangling by design whenever shadow
textures are destroyed mid-run.

Exposure: the Settings time slider, `gfx_sky_time_cycle`, and savegame daytime restore
(Savegame.cpp:285) — any abrupt SetTime with PSSM enabled. "No shadows" configurations
are unaffected; steady-state PSSM (fixed or slowly-advancing time) is soak-stable.

Discriminating experiment (this session): `diag_sky_time` CVar pins the sun at the crash
angle (0.718) from terrain load — no jump ever occurs. Result recorded below.

## 6. Experiment result: the jump is the trigger, the angle is exonerated

`diag_sky_time=0.718` pinned the sun at the exact crash-correlated angle from terrain
load (PID 23081, `RTSS PSSM enabled (2 splits, PCF 2x2)`, `sim_state=1`). The run
**survived 150 monitored seconds** with zero faults at the same low-sun configuration
that dies in ≤ 3 ms – 12 s when reached via a live SetTime jump. Steady-state PSSM at any
tested angle is stable; the corruption is planted by the abrupt single-frame change.
Consequence: a slew (rate-limited approach toward a SetTime target) is a plausible
app-side mitigation, but the safe rate bound is unmeasured — `gfx_sky_time_cycle` at high
`gfx_sky_time_speed` has NOT been tested and may also crash. Left open, precisely scoped.

The dusk screenshot (`05-pinned-dusk-sky-time-working.png`) also visually verifies the
§4 sky fix: warm horizon band, dimmed ambient, correct palette at day fraction 0.718.

## 7. Remaining gap: no visible shadow darkening

At day 0.60 (sun ~54° elevation) with the Daf in-world, no truck-shaped shadow appears
on the terrain (`03/04-afternoon-*.png`). PSSM initializes, shadow RTTs exist, receivers
demonstrably evaluate `texture_worldviewproj_matrix` (that evaluation is where the §5
crash fires), and GL memory shows the maps allocated — but no darkening lands. Suspects,
in probe order: (a) empty caster maps (depth-only caster material/scheme on Vulkan),
(b) depth-comparison mismatch (PF_DEPTH16 + compare-sampler path under glslang),
(c) receiver shadow term present but saturated (e.g. `setShadowColour` > 1.0 semantics
under ADDITIVE_INTEGRATED). Cheapest decisive probe: a diag CVar exposing the existing
shadow-map debug overlay in `ShadowManager::updateShadowTechnique`, which shows at a
glance whether the maps contain caster depth. A desktop A/B is the second probe — the
receiver code is shared, and desktop PSSM visual output has not been re-verified since
the RTSS conversion.

## 7b. Caster probe result (follow-up session)

The `diag_shadow_debug_overlay` CVar (added this session) showed both maps at **clear
depth — no casters rendered at all**. Cause identified by source read: OGRE creates the
shadow-texture viewports with the DEFAULT material scheme; the RTSS depth-caster
technique lives under `MSN_SHADERGEN`, and Vulkan has no fixed-function fallback, so
nothing in the caster pass resolves to a renderable technique. `processPSSM` now sets
every shadow viewport's scheme to `MSN_SHADERGEN`. After the fix, cascade 1 shows real
caster depth structure — **partial**: ground darkening is still absent (receiver side
and/or cascade-0 content still under investigation; parked here on owner redirect to
mobile-UI quality). One further caution for whoever resumes: ~3 minutes into the
overlay run the Mali driver reported **VK_ERROR_DEVICE_LOST** (uncaught
`Ogre::RenderingAPIException` in `destroySwapchain` → abort). The debug overlay samples
a PF_DEPTH16 texture that is also rendered to each frame — a plausible hazard/layout
trigger on this driver — so treat the overlay as a short-inspection tool, not something
to leave running, and re-test device stability with the overlay OFF once shadows darken.

## 7c. Receiver probe result (V-139 session)

Four things were established, three of them by measurement rather than reading.

**(1) PSSM contributes nothing to the final image.** A direct on-device A/B — identical
scene, `diag_sky_time=0.60` (sun ~54°), PSSM on vs `No shadows`, same camera — differs in
**0.16% of sampled world pixels**, scattered across the whole frame with no cluster near
the vehicle, i.e. sampling noise. The ground pixel at (400,450) is **byte-identical**
between the two runs. Whatever the shadow pipeline is doing, it is not reaching the
framebuffer.

**(2) The receiver *does* run.** A new `diag_shadow_debug_pssm` CVar sets RTSS's own
`debug` parameter on the shadow sub-render-state, which compiles `DEBUG_PSSM` into the
receiver and tints each cascade. With it on, **the vehicle tints red** — cascade 0. So the
sub-render-state attaches, the receiver shader is generated, cascade selection executes,
and the `Ogre/DepthShadowSampler` (`compare_test on`, `comp_func less_equal`) is bound by
`IntegratedPSSM3::preAddToRenderState`. This eliminates "the receiver never runs" as a
hypothesis. The terrain does not tint, but that proves nothing either way: the terrain's
PSSM sub-render-state is created by OGRE's own `TerrainMaterialGeneratorA`, not from our
`MSN_SHADERGEN` scheme template, so it never sees our `debug` parameter.

**(3) `setShadowColour` is dead code on this path — and its current value is a trap.**
`ShadowManager::updateShadowTechnique` sets `setShadowColour(0.563+0.5, 0.578+0.5,
0.625+0.5)` = **(1.063, 1.078, 1.125)**, every component above 1.0. It has no effect:
RTSS's `SGX_ApplyShadowFactor_Modulative` does `mix(ambient.rgb, diffCol.rgb,
shadowFactor)`, and `FFPLighting` binds that `ambient` to
`ACT_DERIVED_SCENE_COLOUR` — not to the scene manager's shadow colour. Shadow depth on
this path is therefore *lit minus derived scene colour*, which at a 54° sun is a large
difference (~0.78 vs ~0.13 in red by calculation), so an over-bright ambient is **not**
why shadows are invisible. The line should be removed or corrected regardless.

**(4) The RTSS scheme has zero lights when PSSM is configured.**
`RTSS scheme light count at PSSM setup: 0`, now logged. `IntegratedPSSM3::preAddToRenderState`
returns false when `renderState->getLightCount() == 0`, silently dropping itself. Shadows
are configured at terrain-load **14%**, while the sky and sun are not created until
**25-27%**. Any material whose shader is generated in that window loses its shadow term.
Vehicles spawn later and demonstrably do get it (see 2), and the terrain generator pins its
own render state to light count 1, so this may not be what breaks the terrain - but it is a
real silent-drop hazard.

Two things were tried against it, and the **second is kept**:
- Moving `initShadows()` to after `initLight()` - **no effect, count still logged 0**, and
  reverted. RTSS raises the scheme count when it first *renders* and sees a light, not when
  one is created, so no load-order change can fix it. Worth knowing before anyone tries it.
- Declaring the light up front with `schemeState->setLightCount(1)` in `configureRTSSPSSM` -
  the log now reads **1**, so the gate is genuinely closed and the receiver can no longer be
  dropped during load-time generation. **This did not make shadows appear.** It is kept
  because it removes a real hazard with a verified before/after, not because it fixed the
  symptom; the scene is single-light by design at this tier (V-100/V-123) so declaring 1 is
  honest.

**Tried and rejected:** lambda 0.98 is tuned for three or more cascades and collapses
cascade 0 to ~9 m at this tier - closer than the chase camera sits - so cascade 0 was
suspected of being the empty one the receiver samples (§7b saw caster depth in cascade
**1**). Rebuilding with lambda 0.60 for the 2-cascade case changed **nothing** on device.
The change was reverted rather than shipped unverified; a comment in `ShadowManager.cpp`
records it so the experiment is not repeated.

**Next probe, in order.** (a) Re-run the §7b debug overlay for a *short* inspection and read
cascade **0** specifically - §7b only reported cascade 1 having structure, and §7c shows the
receiver sampling cascade 0. If cascade 0 is empty while receivers sample it, the caster
camera and the receiver disagree about split ranges, and that is the whole bug. (b) Desktop
A/B - still not done, and the receiver code is shared, so a desktop shadow isolates this to
Vulkan/Mali while a desktop miss isolates it to shared logic. (c) If both are inconclusive,
capture the generated receiver GLSL (`ShaderGenerator::setShaderCachePath` or the RTSS
program dump) and read what `SGX_ComputeShadowFactor_PSSM3` actually resolves to - by then
every cheaper hypothesis is exhausted.

## 7d. Resolved (V-140 session): a mask collision, and the SetTime crash unmasked

Both open items in this file are now closed, and neither was where §7c pointed.

### The probe that settled it

`diag_shadow_cascade_stats` logs, per cascade: split range, the projected depth the
receiver compares against, render-target name, viewport visibility mask, and the
caster pass's **triangle and batch counts** from `RenderTarget::getStatistics()`. This
reads counters rather than sampling a live depth texture, so it carries none of the
`VK_ERROR_DEVICE_LOST` risk that makes `diag_shadow_debug_overlay` a short-inspection
tool (§7b).

The first numbers killed the leading hypothesis:

```
cascade 0: 0.50..18.09 m (proj far 0.972355), map 1024x1024, caster pass drew 688 tris / 1 batches
cascade 1: 18.09..350.00 m (proj far 0.998566), map 1024x1024, caster pass drew 688 tris / 1 batches
player actor at 13.89 m from camera, proj depth 0.964001
main viewport drew 17008 tris / 88 batches; entities: 43 casting, 2 not casting, 2 hidden
```

Neither cascade is empty. Cascade 0 spans 0.50-18.09 m, the truck sits at 13.89 m, and
0.964001 <= 0.972355 - so cascade selection was **correct all along** and §7c's red tint
was right, not anomalous. The §7c prediction that "cascade 0 is empty while receivers
sample it" was simply wrong; the earlier arithmetic used a 0.1 m near clip where the real
one is 0.5 m.

The signal was **688 tris in 1 batch against 17008 in 88**, with 43 entities reporting
`castShadows == true`. An inventory log named all 43 - every one part of the truck - and
each carried **visibility flags `0x00000001`**.

### Root cause

OGRE derives the shadow-caster viewport's *visibility* mask from the casting light's
*light* mask:

```cpp
// OgreTextureShadowRenderer.cpp, prepareShadowTextures
shadowView->setVisibilityMask(light->getLightMask() & vp->getVisibilityMask());
```

This fork gives the terrain sun a private mask bit so vehicle lamps cannot displace it
from the terrain's single-light shader slot - `TERRAIN_MAIN_LIGHT_MASK = 0x80000000`
(`GfxScene.h`). RoR gives every movable the visibility flag `DEPTHMAP_ENABLED` = **bit 0**
(`ContentManager.cpp:174`). `0x00000001 & 0x80000000 == 0`, so **every vehicle was culled
out of every shadow map**. Only the terrain, which keeps OGRE's default `0xFFFFFFFF`,
survived - the lone batch. Flat terrain self-shadowing at a 54° sun is invisible, which
is precisely §7c's "0.16% of pixels differ, ground pixel byte-identical".

**Fix:** `TERRAIN_MAIN_LIGHT_MASK = 0x80000001`. Bit 31 stays exclusive to the sun, so the
one-light separation is intact; `DEPTHMAP_DISABLED` (bit 1) stays excluded, which is
correct - particles and flares carry it precisely so they do not cast. Three
`static_assert`s in `GfxScene.cpp` pin the coupling.

**Measured:** caster pass **688 tris / 1 batch → 2224 tris / 33 batches**, viewport mask
`0x80000000 → 0x80000001`, and a truck-shaped shadow with self-shadowing appears on device.

### The §5 crash was never about time of day

With shadows actually casting, the intermittent SIGSEGV went from ~1-in-8 to 4-in-8.
Symbolised, every instance is one stack:

```
Frustum::updateFrustum / isFrustumOutOfDate      <- garbage `this`
AutoParamDataSource::getTextureViewProjMatrix
AutoParamDataSource::getTextureWorldViewProjMatrix
GpuProgramParameters::_updateAutoParams
SceneManager::updateGpuProgramParameters
```

`ACT_TEXTURE_WORLDVIEWPROJ_MATRIX_ARRAY` reads `mCurrentTextureProjector[0..cascades-1]`
unconditionally, and the null guard in `getTextureViewProjMatrix` does not catch a
*dangling* pointer. A time-of-day change reconfigures shadows, which is why §5 saw it
there - but the trigger is the reconfiguration, not the time.

Three patches, in `android/superbuild/ogre-shadow-projector-lifetime-patch.cmake`:

| # | Site | Defect | Effect on crash rate |
|---|---|---|---|
| a | `destroyShadowTextures()` | destroys every shadow camera, clears only projector slot 0 | none measured |
| b | `SceneManager::destroyCamera` | no route clears the array on camera death | none measured |
| c | `resolveShadowTexture()` | `mShadowTextureCameras.size() - shadowIndex` wraps on `size_t`, so the "clamp" is a no-op and the loop reads past the vector; the result is stored as a texture projector | **the fix** |

(c) matters because the projector loop runs *outside* the
`shadowIndex < mShadowTextures.size()` branch, so it also executes for the no-shadow
fallback unit, where the index legitimately exceeds the camera list.

**Attribution, stated plainly:** (a) and (b) are real lifetime hazards with verified
before/after, and are kept - but neither changed the crash rate, which was still 4-in-8
with both applied. (c) was the only change between that build and a clean one.

**Measured: 0 crashes in 32 launches** (22 + 10) against 4-in-8 (Fisher p ≈ 0.006). An
added warning confirms the genuine wrap condition (`shadowIndex > camera count`) fires in
**4 of 10** runs - matching the crash rate it replaced. An earlier "8 of 10" reading was
discarded: it matched Android system-log noise, not this warning.

The desktop build takes OGRE from conan and therefore keeps the upstream defect; these
patches are Android-only and upstreamable.

## 8. State at close

Fixes shipped and device-verified: split-index loop (ShadowManager.cpp), per-frame
`UpdateSky(dt)` call (GfxScene.cpp) + stub removal (SkyManager.h), `diag_sky_time`
diagnostic CVar (Application/CVar/Terrain). Desktop build green (`Trussline.exe` links,
0 errors), host solver suites 21/21 on MinGW and MSVC. Raw crash logs stay outside the
repository (device data policy); this file plus the five screenshots are the sanitized
record. Full tombstones + symbolization: session scratchpad `handsoff-full.log`,
crash-buffer pulls, and llvm-addr2line output against unstripped
`cxx/Debug/2f5k701b/obj/arm64-v8a/libRoR.so` (BuildId 267e9f01…bf815).
