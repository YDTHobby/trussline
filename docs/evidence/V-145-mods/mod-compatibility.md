# V-145 — Mod compatibility: what already works, what breaks, and the first fix

Date: 2026-08-04. Device: Redmi 23106RN0DA, Android 13, Mali-G52, Vulkan 1.1.177.

Goal: content downloaded from <https://forum.rigsofrods.org/resources/> should work in
Trussline where possible.

## 1. The base content question is already answered

`RigsOfRods/content` is **already the entire `content/` submodule** — 39 files, three packs
(`agora`, `dafsemi`, `simple2-terrain`), pinned at `34fefdd`. There is nothing further to
import from that repository; those packs *are* it.

## 2. What already works, by construction

None of this needed building — it is inherited and intact:

| Capability | Where |
|---|---|
| Mod discovery | `CacheSystem` scans `mods`, `packs`, `terrains`, `vehicles` under the user dir |
| In-game downloading | `GUI_RepositorySelector` fetches from the RoR repository into `<user>/mods` |
| Vehicle formats | `RigDef_Parser` and friends — `.truck/.trailer/.load/.airplane/.boat` unchanged |
| Terrain formats | `Terrn2FileFormat`, `OTCFileFormat`, `TObjFileFormat` unchanged |
| Fixed-function materials | `SchemeResolverListener` converts them to Vulkan techniques via RTSS — the same mechanism that carries RoR's ~350 stock materials |
| Uncompressed mod textures | The ASTC work (V-143) redirects only to a `.ktx` sibling **within the same resource group**, so a mod's own PNG/DDS is never shadowed by base content of the same name |

## 3. The first real breakage, and the fix

**Symptom.** A mod material that declares Cg programs parses fine, then has **zero
supported techniques**, and renders as a blank white surface. Trussline deliberately does
not load `Plugin_CgProgramManager` (V-142, LEGAL.md), and roughly fifteen years of
community content ships Cg.

**Why the obvious hook does not work.** The natural place is
`MaterialManager::Listener::handleSchemeNotFound`, which is how this fork already converts
fixed-function materials. It is never called for this case:
`Material::getBestTechnique` returns `NULL` *before* consulting the listener when
`mSupportedTechniques` is empty (`OgreMaterial.cpp:296-301`). A fully unsupported material
therefore never reaches the very hook meant to rescue it — it has to be **swept for**, not
waited for.

**The fix.** `GfxScene::SalvageUnsupportedMaterials()` walks the material list, and for any
material with zero supported techniques drops its vertex/fragment/geometry program
references and recompiles. The pass state underneath — texture units, blending, depth,
culling — is ordinary state RTSS shades perfectly well. The mod loses its custom shader
effect and gets a correctly-lit standard surface instead of a white hole.

It runs in two places, because base and mod content are parsed at different times:
- once on the first frame, since base groups (`ror.material` and friends) are parsed *after*
  `GfxScene::Init`;
- and after each content group is initialised in `CacheSystem`, which is when a mod bundle
  actually arrives.

Materials that already have a supported technique are never touched, so a mod whose shaders
*do* work keeps them.

## 4. Verification

Fixture: `cg-mod-material-fixture.material` in this directory — a synthetic stand-in for a
typical forum mod, declaring a Cg vertex and fragment program over ordinary texture state.
Shipped temporarily and probed with the new `diag_material_probe` CVar.

```
before:  techniques=1 supported=0 -> 0, best scheme='<none>',
         unsupported reason: Pass 0: vertex program ModTest/CgVS cannot be used - not supported
after:   techniques=1 supported=1 -> 1, best scheme='Default',
         unsupported reason: (none)
```

The same sweep also recovered two **real, pre-existing** casualties that had been silently
blank: `Ogre/StencilShadowVolumes` and `Ogre/Debug/ShadowVolumes`.

`diag_material_probe` is retained as mod-triage tooling. A blank surface looks identical
whether the texture is missing, the technique is unsupported, or the material was never
found; the probe prints which it actually is.

## 5. Known remaining breakages, not yet addressed

Recorded honestly rather than implied fixed:

1. **Old `.mesh` files.** OGRE 14 reads older mesh versions but very old ones need
   upgrading; `tools/assets/reencode-ogre-assets.ps1` already wraps `OgreMeshUpgrader` for
   exactly this, but nothing runs it over mod content automatically.
2. **Mod UI built on MyGUI** — retired on mobile, and `mygui.zip` is excluded from the APK.
3. **Mods depending on removed water/sky systems** — a mod naming Hydrax or Caelum
   configuration gets ignored rather than honoured (V-142, V-129).
4. **Trademark/licensing** — unchanged and unaffected by any of this. The constraint in
   LEGAL.md is on *shipping* community content in a package; a player loading their own
   download at runtime is ordinary modding and a different question entirely.
5. **Scale.** This is verified against one synthetic fixture and the stock content. It is
   not a claim that arbitrary forum mods work — the next step is a survey against real
   downloads.

## 6. End-to-end bundle test (added same session)

The material probe above verifies the *fix*; this verifies the **whole chain** a
downloaded mod goes through. A bundle was built from GPLv3 base content — renamed truck
definition, own GUID/fileinfo, own textures — carrying a material shaped exactly like a
forum vehicle mod: a Cg-shaded body pass over ordinary texture state plus an additive
emissive pass. Installed as `files/mods/testmod.zip`, i.e. where a download lands.

Observed, in order:

```
[RoR|ModCache] Adding archive '/data/.../files/mods/testmod.zip'
[RoR|ModCache] Preparing to add file 'TL-testmod.truck'
[RoR|Diag]     Preselected Truck: Trussline Mod Loader Test Truck (TL-testmod.truck)
               Creating resource group {bundle USER:/mods/testmod.zip}
[RoR|Gfx]      Material 'TLTest/bodywork' named GPU programs this build cannot supply
               ... stripped them and recovered a shadeable technique
[RoR|Gfx]      Recovered 1 otherwise-blank material(s)
               ===== DONE LOADING VEHICLE
```

The truck spawns **fully textured, lit and casting a shadow**
(`01-mod-bundle-spawned-cg-salvaged.png`) where without the salvage it would have been a
blank white shell. Discovery, parsing, bundle group creation, material recovery, spawn and
render all work on an unmodified device install.

This is still not a claim about arbitrary forum content — see §5 — but it does mean the
mod *pipeline* is verified end to end rather than inferred, and the fixture is checked in
(`mod-bundle-fixture.material`) so it can be re-run.

## 7. Real forum downloads are blocked by the site, not declined (added same session)

Attempting to survey actual forum resources programmatically fails at the source.
Both `https://forum.rigsofrods.org/resources/` and the forum root return:

```
Access Denied: error code 9e4edb5b6b850c41
```

The site is behind **Anubis** bot protection, which denies automated requests site-wide —
so the resource index cannot even be *read*, let alone a mod downloaded. This is a hard
technical blocker: surveying real forum content requires a human with a browser session.
Recorded so nobody re-attempts it expecting a different result.

## 8. Terrain mods and obsolete system references (added same session)

§5 listed "mods depending on removed water/sky systems" as an untested breakage class.
It is now tested, and it is **not** a breakage.

A terrain mod bundle (`terrain-mod-fixture.terrn2`, built from GPLv3 base geometry) was
installed to `files/mods/` naming three systems this build no longer has:

```
CaelumConfigFile = simple2.os
CaelumFogStart   = 100
CaelumFogEnd     = 1000
HydraxConfigFile = HydraxDemo.hdx
Water=1
```

Result: discovered by the cache, parsed, `LOADING TERRAIN TLterrain.terrn2` →
`TERRAIN LOADING DONE`, `Initializing Water Subsystem`, `sim_state=1`, named correctly
as "Trussline Mod Terrain Test", and it renders — with the **replacement** Trussline water
serving a terrain that asked for Hydrax (`02-terrain-mod-obsolete-systems.png`). Zero
fatal signals. The obsolete keys are parsed into fields nothing reads, which is the
desired behaviour: ignored, not fatal.

This also extends mod coverage past vehicles to the terrain content class.

**Still untested:** old `.mesh` binary versions (no old-format mesh available to construct
one from), and mod AngelScript. Neither can be synthesised honestly from base content.

## 9. The in-game downloader was silently broken by the same bot protection

The most consequential finding for "downloaded mods should work", and it is not about
rendering at all.

`GUI_RepositorySelector` downloads mods with libcurl from
`https://forum.rigsofrods.org/resources/{id}/download?file={id}` — **the same host that
blocks automation**. Verified against the live site on 2026-08-05:

| client | HTTP status | body |
|---|---|---|
| plain `curl` | **200** | Anubis challenge page |
| `curl` with a browser User-Agent | **200** | Anubis challenge page |

```
<title>Making sure you're not a bot!</title>   (7431 bytes, text/content-type text/html)
```

Anubis answers non-browser clients with a **JavaScript proof-of-work challenge served at
status 200**. The download code checked only:

```cpp
if (curl_result != CURLE_OK || response_code != 200)   // passes!
```

so the challenge HTML was written into `<mod>.zip`, `MSG_NET_DOWNLOAD_REPOFILE_SUCCESS`
was posted, and the player received a "successfully downloaded" mod that is a 7 KB web
page. It would then fail later as an unreadable archive, with an error pointing nowhere
near the real cause.

**Fixed:** the payload is now checked for a ZIP local-file-header magic (`PK\x03\x04`,
plus the empty/spanned variants) before success is reported. When it is not an archive the
download fails properly and the console says what to do:

> Could not download '<name>': the repository returned a bot-protection page instead of
> the file. Download it in a web browser and place the .zip in your 'mods' folder.

That workaround is known to work end to end: §6 and §8 install mods by dropping a `.zip`
into `files/mods/`, which is exactly the manual path this message directs players to.

**Not fixed, and out of scope here:** actually solving the proof-of-work challenge in-game.
That is a deliberate anti-automation measure on someone else's server; working around it is
a policy decision for the project, not a bug fix.

## 10. Old `.mesh` binaries: gap #1 from §5 is now tested (added 2026-08-05)

§5 item 1 was recorded as untested because nothing in the tree is old enough to test with.
That reasoning was wrong in a way worth naming: the fixture did not have to be *found*, it
could be *made*. `OgreMeshUpgrader` downgrades as well as upgrades.

Meshes written as `[MeshSerializer_v1.30]` (OGRE 1.0, ~2005) and `[MeshSerializer_v1.41]`
(OGRE 1.7, ~2010 — the era most surviving community content comes from) were installed in a
mod bundle and spawned from the in-game vehicle selector on the Redmi. **Both loaded**, each
with OGRE's `uses an old format …; upgrade with the OgreMeshUpgrader tool` warning and no
error, no failed load, and no fatal signal.

This also corrects ROADMAP § 8.1, which asserted `.mesh` survives "**if** re-encoded".
Re-encoding is worth doing for size and LODs; it is not a compatibility gate.

Full recipe, the reader-version table, and the exact log lines:
`old-format-mesh-fixture.md`. Screenshot: `03-old-format-mesh-mod-spawned.png`.

Still untested from §5: `v1.20`/`v1.10` (readers exist, but `exportMesh` refuses to *write*
pre-1.0, so no fixture can be produced this way), skeletons and animations, malformed rather
than merely old meshes, MyGUI-based mod UI, and mod AngelScript.
