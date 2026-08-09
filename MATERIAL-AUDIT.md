# Trussline base-content material audit

Status: **complete for the current GPLv3 base-content pool (V-88, 2026-08-01).**

This document closes the Phase 3 exit criterion that the material audit cover all base content. It is an inventory and readiness statement, not a claim that every optional legacy effect is already suitable for Android. The water and Caelum boundaries are called out explicitly below.

## Reproduce the audit

Run from the repository root after building or staging the desktop content archives:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass `
  -File tools/assets/audit-base-materials.ps1
```

The script fails if the archive pool changes, a canonical logical content hash changes, a content-carried shader/program/mesh appears, a direct texture or material reference stops resolving, one of the reviewed shared prop meshes changes, a transitive prop/wheel/sky material or texture disappears, Caelum becomes active, or the reviewed water boundary changes. ZIP container hashes are printed for artifact identification; the pinned logical hashes are computed from sorted entry names and uncompressed entry hashes, so harmless ZIP timestamps and entry order do not invalidate the audit.

## Scope and provenance

The entire content pool is the `content` submodule at commit `34fefdd126784bf87b068fc283f812525d159dd7`, sourced from `RigsOfRods/content` and carrying its GPLv3 `LICENSE`. No community-mod archive is in scope or permitted in a shipped package.

| Packaged archive | Entries | Logical SHA-256 | Authored render content |
|---|---:|---|---|
| `agora.zip` | 7 | `3998E90020DEF97584F66FE73F15F304681DBA12FC1240CF0AB3AFE133D373EC` | Two Agora truck definitions, one body material, diffuse and emissive textures |
| `dafsemi.zip` | 11 | `2B30FFC3B3721FA3E2EE122D4F83BCA463F1C48296AD556BE6B17B65A90F142A` | Daf truck plus two trailers, three materials, four material textures |
| `simple2-terrain.zip` | 19 | `73842BC1278BF93D1CBC805923EEEFC6DB7CA012F38E671F3E5FB4BD17064AF5` | Three flat-terrain variants, two terrain-layer pairs, Sandstorm sky selection, inactive Caelum config, one water-enabled variant; V-126 removes the playable terrain's legacy editor-grid declaration |

There are **37 entries total**, including exactly three `.material` files with four declarations. There are no `.cg`, `.program`, `.glsl`, `.glsles`, `.glslang`, `.hlsl`, `.mesh`, or `.skeleton` payloads in any content archive. Vehicle flexbody/submesh geometry is authored in the truck/trailer definitions; the only binary meshes they name are four shared engine props audited transitively below.

**Test-only relief boundary (V-179):** `tools/assets/generate-performance-relief.py` may create `trussline-performance-relief.zip` under a gitignored diagnostic data root. It is deliberately outside the three-archive shipping pool and the Android content manifest. The archive contains original mathematical height data/terrain definitions plus byte-for-byte copies of the two audited Simple2 gravel layer textures above, carries its own GPLv3 provenance note, and is deterministic (current SHA-256 `74305020c563af30321e04e5f56dddff27aa30abc3e27968b99aff9064e67fe8`). It exists only to measure non-flat terrain geometry without importing unlicensed community terrain; it does not expand the shippable content claim.

## Vehicle materials

All four content-local materials are ordinary OGRE declarations naming no vertex or fragment program and inheriting no other material; Vulkan renders them through Trussline's RTSS scheme resolver. Since ROADMAP 6.2 they additionally carry an `rtshader_system { lighting_stage metal_roughness }` block on their lit passes, which selects OGRE's Cook-Torrance metallic/roughness lighting stage. That remains a *generated* path — no shader source enters the archives, so the Cg-free and no-content-carried-programs guarantees are unaffected and the audit still reports zero forbidden payloads.

Roughness and metallic are carried in `specular.rg`, which is where `CookTorranceLighting` reads them when no metal/roughness map is supplied. `shininess` is left at 0, so this does not enable a fixed-function specular highlight on any fallback path. Metallic is 0 throughout: with no authored metal/roughness maps, a non-zero metallic would tint all specular by the albedo and delete the diffuse lobe, turning a plain diffuse texture into dirty chrome.

| Material | Consumers | Pass behavior | Roughness | Local textures | Result |
|---|---|---|---|---|---|
| `95bbUID-tracks/agora` | `95bbUID-agoras.truck`, `95bbUID-agoral.truck` globals | PBR alpha blend/rejection base pass; additive emissive pass with depth writes and lighting off | 0.35 (painted panel) | `95bbUID-bus2.dds`, `95bbUID-bus2_emissive.dds` | Resolves; Cg-free RTSS path |
| `b6b0UID-tracks/semi` | `b6b0UID-semi.truck`, `b6b0UID-semi.trailer` globals | PBR alpha blend/rejection base pass; additive emissive pass with depth writes and lighting off | 0.35 (automotive paint) | `b6b0UID-semi.dds`, `b6b0UID-ampliroll_emissive.dds` | Resolves; Cg-free RTSS path; visually exercised by V-78/V-87 |
| `b6b0UID-tracks/semihelp` | Daf truck `help` section | One PBR textured pass | 0.75 (matte print) | `b6b0UID-semihelp.dds` | Resolves; Cg-free RTSS path |
| `b6b0UID-tracks/semiflat` | `b6b0UID-semiflat.trailer` globals | One PBR textured pass | 0.65 (worn painted steel) | `b6b0UID-semiflat.dds` | Resolves; Cg-free RTSS path |

The emissive passes stay fixed-function deliberately: they are additive light contributions rather than shaded surfaces, and `CookTorranceLighting::preAddToRenderState` declines any pass with `lighting off` regardless.

The vehicle files also name five shared wheel materials: `tracks/wheelface`, `tracks/wheelfaceb`, `tracks/wheelband1`, `tracks/wheelband2`, and `tracks/ttwinwheelface`. All live in `resources/materials/ror.material`; their five DDS textures resolve under `resources/textures` and RTSS supplies the Vulkan techniques. They were ported to the same metallic/roughness stage in ROADMAP 6.2, split by surface so a tyre does not reflect like a hub: the two `wheelband` materials are rubber at roughness 0.9, the three hub faces are semi-gloss paint at 0.55. These are shipped resources rather than pinned content, so the port does not affect the archive hashes above.

The four named shared prop meshes and their binary submesh dependencies are:

| Mesh | SHA-256 | Submesh materials | Textures |
|---|---|---|---|
| `dashboard.mesh` | `1A57D31A954901156F84BE3E3277778462F30B48CD6BC811B608E5FD08DF3571` | `dashboard`, `renderdash` | `dashboard.dds` |
| `leftmirror.mesh` | `22EA959D18E5A42CC8DE9129D5AFE7FF1F1FBE734EEF504B84338B7FCBEA9ACB` | `mirror` | `mirror.dds`, `mirrorlayer.dds` |
| `rightmirror.mesh` | `55DD70C0AA9D5F87660A6E7F1C99E2050148AD1A317F854EAA35D3070E1FA046` | `mirror` | `mirror.dds`, `mirrorlayer.dds` |
| `seat.mesh` | `9CD72D0DF7E8572D3AAF027BC4A73CC3C206F1D462813A338158C3CC0D1217E9` | `seat` | `seat.dds` |

The audit reads the OGRE `M_SUBMESH` records directly and then resolves each material declaration and texture under `resources`. These materials are fixed-function and Cg-free. The old `renderdash` feature is disabled only in the deterministic vehicle smoke because its separate MyGUI render-to-texture geometry is visually obsolete on the pre-rotated Android surface (V-79); its material itself resolves.

### Managed-material correction

None of the five truck/trailer definitions contains a `managedmaterials` block. The current GPLv3 pool therefore does **not** consume the ported nicemetal templates. V-30 remains valid compile/load evidence for all six nicemetal variants, but V-78/V-87 are visual evidence for the content-local fixed-function material translated by RTSS, not for nicemetal. This corrects the earlier V-78 wording in ROADMAP/HANDOFF without weakening the vehicle result.

## Terrain materials

Simple2 has no authored `.material` file. Both master OTCs are flat, single-page configurations using stock OGRE 14.5.2 `TerrainMaterialGeneratorA`, whose Vulkan shader techniques are generated through RTSS.

| Page | Layer scale | Diffuse/specular | Normal/height | Generator options |
|---|---:|---|---|---|
| `simple2-page-0-0.otc` | 3.3 | `simple2-gravel_diffusespecular.dds` | `simple2-gravel_normalheight.dds` | Normal/specular on; parallax, global colour, lightmap, depth shadows off |
| `simple2_a-page-0-0.otc` | 3.0 | `simple2-asphalt_diffusespecular.dds` | `simple2-asphalt_normalheight.dds` | Same |

All four layer textures resolve locally. The page files retain `simple2.png` as their first legacy heightmap field even though that image is absent. This is safe and intentional for this content: both master files set `Flat=1`, and `TerrainGeometryManager::SetupGeometry()` defines a constant-height terrain and returns without loading the page heightmap.

All three `.terrn2` variants select shared material `tracks/skyboxcol`. It resolves to a fixed-function skybox material in `resources/materials/ror.material`, and all six `cloudy_noon_{bk,dn,fr,lf,rt,up}.dds` cube faces resolve.

## Explicit replacement boundaries

### Android compressed-sibling overlay (V-175)

The source archives and the logical hashes above remain unchanged. Android packaging retains every authored texture as the lookup/fallback name and adds manifest-listed ASTC `.ktx` siblings in the same resource group; OGRE may select only a sibling owned by that group, so base content cannot shadow a mod texture with the same basename. The final verified payload contains 505 ASTC siblings and 10 authored-only textures.

The four Simple2 terrain layer DDS files in the table above are deliberately among the authored-only set. On the reference Mali-G52, their all-zero DXT5 alpha produces black or corrupt RGB when sampled from the generated ASTC form. Forcing alpha opaque happens to restore colour but changes the authored specular/height channels, so that workaround is rejected. Device logs confirm those four load through the RGBA fallback while Daf, shared resources, HUD textures, particles and other converted content upload as ASTC. This is a packaging overlay only; it does not change the GPLv3 content closure or any pinned source/archive digest.

These entries are covered by the audit but are not claimed ready as active Android effects:

- `simple2_w.terrn2` is the only map with `Water=1`. **The water boundary closed in V-142:** the legacy `Examples/FresnelReflection*` modes, their `Example_Fresnel.cg`/`Example_FresnelPS.asm` sources and the Hydrax alternative are deleted, and active water now renders through the owned `Trussline/Water` unified shader (`resources/managed_materials/trussline_water*`) plus the fixed-function `tracks/seabottom` bottom plane and the shipped `water.dds` detail texture — all Cg-free and RTT-free. Water is shippable; device-verified on the Redmi at dusk (`docs/evidence/V-142-water`).

- `simple2.os` is a legacy Caelum configuration. Every `.terrn2` contains its `CaelumConfigFile` line only as a comment, so **zero** base maps activate Caelum. The eight remaining Caelum Cg files are likewise replacement-bound. Enabling the old file manually is outside the supported base-content configuration.

This is why the audit can be complete while Stage 5 remains open: every base-content path is identified, and the only two legacy shader systems are disabled and explicitly fenced rather than silently omitted.

## Result

The currently active Phase 3 scene—Simple2 dry terrain, Sandstorm sky, and the Daf truck—has a fully resolved, Cg-free material dependency graph on Android. Agora, both Daf trailers, both Simple2 surface variants, all explicitly selected wheel materials, and all four shared prop meshes also resolve statically. The formerly non-ready optional paths are both closed: the sky replacement removed Caelum, and V-142's water replacement removed Hydrax and the fresnel path — leaving **zero `.cg` files in the working tree** and the desktop `plugins.cfg` no longer loading the Cg plugin.

Any new archive, changed logical archive digest, changed shared prop mesh, newly active Caelum reference, new water map, content shader/program, or unresolved material/texture makes `audit-base-materials.ps1` fail and requires this document to be reviewed and updated.
