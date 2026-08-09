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

## Open — the world renders black after spawning this mod

`03-spawned-but-black-view.png`. The vehicle spawns and the sim is genuinely
running (speed climbs 3 → 4 km/h, HUD live, touch controls responsive), but the
viewport is black: terrain and sky included, not just the vehicle. Cycling the
camera does not change it. The same session rendered the Daf on Simple2 normally
before the mod was spawned.

No Trussline-side exception, OGRE error or material failure appears in the log —
the only errors present are unrelated system Wi-Fi/Bluetooth noise. So this is
not a thrown failure but something about scene or camera state after this
bundle's materials load.

**Not diagnosed, and deliberately not guessed at.** Candidates worth eliminating
in order: camera attached inside the mod's geometry; a managed material altering
scene-wide RTSS state; the skin's material replacements affecting the terrain
group. `diag_material_probe` (V-145) is the tool for the second and third.

This does not block the install path, which is what V-187 set out to verify, but
it does block the claim that a real forum mod is *playable* — as opposed to
installable and spawnable.
