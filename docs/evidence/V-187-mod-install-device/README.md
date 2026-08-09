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

## Diagnosed — not a rendering failure, but see the correction below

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

`04-camera-inside-geometry.png` was read at the time as the camera sitting
inside the **Daf** — the actor already in the session — because the new vehicle
spawns at `getRotationCenter()` of the existing one. An actor-placement offset
was written against that reading. **It did not fix the frame**, and the reading
does not survive the follow-up below.

## Correction — the placement reading was wrong too

Two claims above were inference from screenshots, and both are now disproven by
measurement. Recorded in full because the same mistake was made twice in one
session: *a black frame is not evidence of what failed*, and neither is a blue
one.

**The camera is not the whole story.** Loading the Falcon as `Preselected Truck`
in a fresh session — one actor, no Daf, no menu — renders the world correctly:
terrain, sky, lighting, all present. So spawning this mod does not black out the
scene. The failure needs the *second* actor spawned from the mobile menu while
already seated in the first; that is the reproduction, and it is still open.

**The Falcon is barely rendered even in the good frame.** All that appears is a
small cluster of wheel fragments. This matches the log, which repeats
`FLEXBODY ERROR ... VX / VY / REF node not found` for `XBGTbonnet.mesh` and
others several hundred times: the flexbody meshes never bind to nodes, so most
of the car has no visual. Much of what "black screen" looked like is a car that
is not there. This is a genuine mod-compatibility defect and belongs to Phase
8.1 import validation, not to the camera.

**The camera is not it, and that is now measured rather than argued.** The probe
prints the camera position, the player actor's position and bounding box, and a
containment test, so the question stopped being a matter of reading screenshots:

```
14:06:24: [RoR|Camera] probe: behavior=2 cam=(519.11, 7.40, 475.70)
  actor='XBcoupe.truck' pos=(522.47, 0.33, 487.30) dist=14.00 inside=0
  aabb=(520.76, -0.05, 484.32)-(523.97, 1.44, 489.66)
```

Fourteen metres out, seven metres up, `inside=0` — and the frame is still black.
Every camera reading in this file before this line was wrong.

**The camera does skip its re-frame, and that is real (but separate).** `CameraManager::
SwitchBehaviorOnVehicleChange` passes `reset = new_behavior != m_current_behavior`,
so changing from one vehicle to another — both `CAMERA_BEHAVIOR_VEHICLE` —
resets nothing. The log shows it plainly:

```
13:15:23: [RoR|Camera] Activated behavior 2 (reset=true)
13:15:23: [RoR|Camera] Vehicle chase reset: radius=4.584 distance=14.000
13:15:48: [RoR|Camera] Activated behavior 2 (reset=false)     <- new vehicle, no re-frame
```

`CameraBehaviorVehicleReset()` is where the Android framing lives, so the chase
distance and pitch stay tuned to the *previous* vehicle's radius. Tapping `CAM`
forces the missing reset and the log confirms it re-frames to the Falcon
(`radius=3.537 distance=10.000`). Worth fixing on its own; not proven to be the
black frame.

## What the black frame is not

Each line below is a ruled-out cause, not a suspicion. Recorded so the next
attempt does not spend a device cycle re-running them.

| Ruled out | How |
|---|---|
| The mod itself | Falcon alone as `Preselected Truck` renders the world correctly |
| Camera inside geometry | `inside=0` at `dist=14.00`, frame still black |
| Camera never re-framed | fixed and verified `reset=true`; frame still black |
| The shadow pass | `Shadow technique=None`, restart, same black frame |
| Material salvage stripping base materials | `SalvageUnsupportedMaterials` recovered **0** at the spawn (2 at startup, both `Ogre/*ShadowVolumes`) |
| Culling / a camera outside the world | 116,450 tris / 197 batches rendered |
| A loading or fade overlay left up | no `PleaseWaitUI` activity at the spawn |

The reproduction is now exact and cheap: load `simple2` with the Daf, then
spawn the Falcon from the mobile vehicle selector. One actor never fails; two
always do. The sky stays visible while everything else goes black, and the sky
is the one surface built from a material created in code rather than parsed
from a script.

The one thing measurably different about the mid-session path, not yet shown to
be the cause: loading a vehicle bundle adds the base `TEXTURES`, `MATERIALS`
and `MESHES` packs to the *mod's* resource group (`CacheSystem.cpp`, the vehicle
branch of `LoadResource`), so `initialiseResourceGroup` re-parses the entire
base material and program library - `ror.material`, `managed_mats.material`,
`trussline_pbr.program` and the rest - into a second group while the scene is
live. That is upstream RoR's design and is presumably fine on desktop. Whether
it is fine against RTSS-on-Vulkan with a scheme-resolver listener is the open
question, and the next thing to test.

## The fps drop is physics, not triangles

The earlier reading here — 116k tris and 197 batches against the Daf's 1.5k /
4 — described the drop as a content-weight and draw-call problem. The probe
reports physics alongside the render counters, and it says otherwise:

| State | Frame | of which physics |
|---|---:|---:|
| Daf alone | 33.3 ms | 15.8 ms |
| Falcon spawned | 65.4 ms | 63.4 ms |

Physics went from *half* the frame to **97%** of it. Everything that is not the
solver costs ~2 ms with 138 batches on screen. The frame is no longer paced at
30 Hz because the solver alone overruns the budget; the triangle count rose 8×
and cost almost nothing. Steady state settles at 15-17 fps, not the 13.7 first
recorded, which was sampled during the flexbody error storm.

**Any complexity budget for imported content therefore has to be expressed in
nodes and beams, not triangles.** Debug build, `-Og`, asserts live — the
absolute numbers are pessimistic and a Release re-measure is still owed. The
*ratio* between the two rows is the finding, and it does not point at the
renderer.
