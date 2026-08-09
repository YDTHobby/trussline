# Old-format `.mesh` fixture (V-153)

Recipe, not binaries. The `.mesh` files are derived from shipped GPLv3 base
content and are trivially regenerable, so only the steps are kept here — the
same reason the Cg material fixture lives in this directory rather than in
`resources/`, where it could ship.

## Why this fixture exists

`V-145` listed three mod-compatibility gaps as **genuinely untested**, and said
so rather than implying they worked. The first was old `.mesh` binary versions:
community content for Rigs of Rods spans roughly fifteen years, and a large part
of it was serialized by OGRE versions long predating 14.5.2. The note recorded
that no old-format mesh existed in the tree to build a fixture from.

That was true, but it was not a blocker — an old-format mesh can be *made*.
`OgreMeshUpgrader` downgrades as well as upgrades.

## Recipe

`OgreMeshUpgrader.exe` ships in the desktop conan OGRE package:

```
C:\Users\nico1\.conan2\p\b\ogre<hash>\p\bin\OgreMeshUpgrader.exe
```

Take any current-format mesh from `resources/meshes.zip` — `seat.mesh` is small
and is already referenced by the existing mod fixture, so its material resolves
from base content without adding anything:

```
OgreMeshUpgrader.exe -V 1.0 seat_v10.mesh     # -> [MeshSerializer_v1.30]
OgreMeshUpgrader.exe -V 1.7 seat_v17.mesh     # -> [MeshSerializer_v1.41]
```

`-V` accepts `1.10, 1.8, 1.7, 1.4, 1.0`. Version 1.0 writes `v1.30`, which is
the oldest format `MeshSerializer::exportMesh` will produce — it refuses
`MESH_VERSION_LEGACY` (pre-1.0) explicitly. The reader supports two formats
older still (`v1.20`, `v1.10`), which therefore cannot be exercised this way.

Rename the results into the mod bundle and reference them from the fixture
truck's `props` section, which is the cheapest way to get a mesh instantiated on
a spawned mod vehicle:

```
props
;ref,x,y,offsetx,offsety,offsetz,rotx,roty,rotz,mesh
1,4,50,  1.0, 0.1, 0.2, 0, 0, 0, TLold-v10.mesh
1,4,50,  2.4, 0.1, 0.2, 0, 0, 0, TLold-v17.mesh
```

Zip the bundle and install it the way a player's download would land:

```
adb push oldmeshmod.zip /data/local/tmp/oldmeshmod.zip
adb shell "run-as org.trussline.game sh -c 'cat /data/local/tmp/oldmeshmod.zip > files/mods/oldmeshmod.zip'"
```

(Use PowerShell for the `adb` calls. Git Bash rewrites `/data/local/tmp` into a
Windows path and the push silently lands somewhere useless — it creates a
zero-byte file at the destination, which looks like success.)

## What OGRE 14.5.2 actually accepts

`MeshSerializer`'s constructor registers a reader per format
(`OgreMeshSerializer.cpp:59-84`):

| Version string | Reader | Era |
|---|---|---|
| `[MeshSerializer_v1.100]` | `MeshSerializerImpl` | current |
| `[MeshSerializer_v1.8]` | `MeshSerializerImpl_v1_8` | OGRE 1.8 |
| `[MeshSerializer_v1.41]` | `MeshSerializerImpl_v1_41` | OGRE 1.7 |
| `[MeshSerializer_v1.40]` | `MeshSerializerImpl_v1_4` | OGRE 1.4 |
| `[MeshSerializer_v1.30]` | `MeshSerializerImpl_v1_3` | OGRE 1.0 |
| `[MeshSerializer_v1.20]` | `MeshSerializerImpl_v1_2` | legacy |
| `[MeshSerializer_v1.10]` | `MeshSerializerImpl_v1_1` | legacy |

`importMesh` picks the reader by version string and warns — `"uses an old format
… upgrade with the OgreMeshUpgrader tool"` — rather than failing. An unknown
string throws `Cannot find serializer implementation for mesh version`.

Reading the table is not the same as running it, which is the point of the
fixture.

## Result (Redmi 23106RN0DA, arm64, Vulkan, 2026-08-05)

Cache picked the bundle up on restart:

```
[RoR|ModCache] Adding archive '/data/user/0/org.trussline.game/files/mods/oldmeshmod.zip'
[RoR|ModCache] Preparing to add file 'TL-testmod.truck'
```

Spawned from the in-game vehicle selector, which listed it with metadata parsed
from the `.truck` (`Trussline Mod Loader Test Truck`, authors, `4x2`, `10.00 t`):

```
Mesh: Loading TLold-v10.mesh.
Warning: TLold-v10.mesh uses an old format [MeshSerializer_v1.30]; upgrade with the OgreMeshUpgrader tool
Mesh: Loading TLold-v17.mesh.
Warning: TLold-v17.mesh uses an old format [MeshSerializer_v1.41]; upgrade with the OgreMeshUpgrader tool
```

No `Cannot find serializer implementation`, no mesh load error, no fatal signal,
actor spawned and rendered alongside the base-content Daf
(`03-old-format-mesh-mod-spawned.png`).

## What this does and does not establish

**Does:** an OGRE 1.0-era and an OGRE 1.7-era `.mesh` both load and instantiate
on the shipping Android build, warned about but not rejected. OGRE 1.7 is the
era most surviving Rigs of Rods community content was authored in, so this is
the version that matters most.

**Does not:** `v1.20` and `v1.10` have readers but cannot be produced by
`OgreMeshUpgrader`, so they stay untested. This also says nothing about meshes
that are *malformed* rather than merely old, nor about skeletons/animations —
the fixture mesh is static geometry. And it remains a synthesized fixture: the
survey of real forum downloads is still blocked by the site's bot protection
(V-149).
