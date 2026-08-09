# V-187 — Install-from-file, first device run

Date: 2026-08-09. Device: Redmi `23106RN0DA`, Android 13, Mali-G52, arm64 debug build.
Content: `XBGTfalcon.zip`, a real 2012-era community vehicle pack (48.07 MB, 301 files).

This is the first end-to-end exercise of the Phase 8.3 install path on hardware.
It found two defects that no amount of synthetic testing would have.

## What works

| Step | Result |
|---|---|
| MODS card renders with the per-class script warning | ✅ `01-installed-mods-card.png` |
| `trusslineRequestModInstall` → system document picker | ✅ picker opened; JNI name-binding correct |
| MIME filter | ✅ the `.zip` is selectable, a sibling `.apk` is greyed out |
| Copy to app-private storage | ✅ 48,069,453 bytes, byte-exact with the source |
| JNI callback → native | ✅ `ok=1`, path delivered |
| `ParseSingleZip` → cache | ✅ 5 trucks + 4 skins, matching the archive exactly |
| Modded vehicle in the selector, with authors and preview | ✅ `02-modded-vehicle-in-selector.png` |
| Skin selector | ✅ 24 entries, matching `XBcoupe.skin`'s 24 definitions |
| INSTALLED MODS card + removal | ✅ card appears, removal works, card hides when empty |

## Defect 1 — the install summary counted the wrong thing (fixed)

First run reported **"Installed - 137 items added."** The archive has 9 definition
files, so this looked wrong. It was not: the four `.skin` files carry 24 + 20 +
44 + 44 = **132 individual paint schemes**, the cache makes an entry per skin,
and 132 + 5 trucks = 137. The number was true and useless.

Now counted per class: **"Installed - 5 vehicles and 132 skins."** Same data,
phrased as something a player can act on.

## Defect 2 — a debug assert aborted on real mod content (fixed)

Spawning the vehicle **crashed the process**: `signal 6 (SIGABRT)`, tombstone_30.

```
Abort message: 'ActorSpawner.cpp:7603:
  void RoR::ActorSpawner::AssignManagedMaterialTexture(...):
  assertion "tus" failed'
```

`ROR_ASSERT` is plain `assert()`, so this aborts under Debug and compiles away
under Release — where the existing `if (tus)` guard would have skipped the
texture silently. The two builds disagreeing about whether a mod is loadable is
worse than either behaviour on its own.

The deeper point: **mod data is untrusted input, and asserting on it is the wrong
pattern.** A managed material declaring fewer texture units than the template
expects is a property of the content, not an engine invariant. It now logs a
warning naming the material and continues:

```
[RoR|Actor|Warning] 1973 Ford Falcon XB coupe (managedmaterials):
  Managed material 'XBGTtyre' has no texture unit for media #1 ('...'); skipping.
 ===== DONE LOADING VEHICLE
```

After the fix the same vehicle spawns, the process survives, and the simulation
runs — gear and speed update live.

## Diagnosed — not a rendering failure; the camera is inside geometry

`03-spawned-but-black-view.png` looked like a total render failure: black
viewport, terrain and sky included, while the sim ran underneath. It is not.

`diag_overdraw_stats` settles it by measurement rather than inspection:

| State | Submitted |
|---|---:|
| Baseline, Daf on Simple2 | 1,566 tris / 4 batches |
| After spawning the modded Falcon | 116,450 tris / 197 batches |

Geometry is being submitted and drawn. That rules out the two hypotheses this
file previously listed first — culling and a camera outside the world — and
rules out a scene-wide material or RTSS fault, since a broken scheme would not
raise the batch count.

`04-camera-inside-geometry.png`, taken with the probe running, shows what is
actually happening: terrain is visible at the top right, and the blue mass
filling the frame is the **Daf** — the actor already in the session. The new
vehicle spawns at or near the existing one and the camera ends up inside a
vehicle body, so the frame is mostly interior surfaces lit from outside.

**This is an actor placement and camera question, not a graphics defect.** The
remaining work is to spawn a new actor clear of existing ones, or to move the
camera to the newly spawned actor on spawn. Neither is a mod-compatibility
problem, and neither blocks the install path.

Also measured, and separately worth acting on: fps fell from 30 to **13.7** with
the Falcon spawned. 116k tris against the Daf's 1.5k is a real content-weight
finding for R-21's "production art" gap — this single 2012 vehicle is roughly
75× the triangle load of the base content, on the LOW tier's reference device.

## Correction to an earlier reading

The first pass through this session reported "the world renders black" as an
open graphics defect. That was wrong, and it was wrong because it was based on
looking at a screenshot rather than measuring what the renderer was doing. The
probe took one command and produced the answer directly. Recorded because the
mistake is the reusable part: a black frame is not evidence of *what* failed.
