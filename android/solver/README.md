# Solver C-ABI extraction seed

This directory turns the Phase 0 API sketch into a compiled, C-compatible
boundary. The Spike B harness uses this API exclusively.

Current scope is deliberately narrow: `trussline_solver.cpp` contains faithful
transcriptions of the dominant `Actor::CalcBeams` and `Actor::CalcNodes` loops,
flat ground/environment callbacks, fixed-step accumulation, actor lifecycle,
input storage, copy-out state, and counters. It is still the same lower-bound
kernel as V-14. It is **not** the complete `Actor` solver and must not be used to
claim that ROADMAP 1.2 Steps 3–6 are complete.

V-41 adds the first real production solver source to this standalone build:
`source/main/physics/DifferentialsMath.cpp` contains the unchanged scalar
split/open/viscous/locked torque kernel. Localization and mode-name display stay
in the full application's `Differentials.cpp`.

The boundary guarantees:

- valid C11 public header, verified by `header_smoke.c`;
- no OGRE, STL, JNI, platform, or renderer type in the public ABI;
- the same OGRE-free `source/main/utils/Vec3.h` implementation used by the
  extraction work, guarded by a C-ABI size assertion;
- solver-owned `SimReal`, `SimAxisAlignedBox`, and steady-clock `SimTimer`
  contracts, verified without linking OGRE by `sim_value_types_test.cpp`;
- the solver-critical scalar/PRNG `ApproxMath.h`, with OGRE vector conveniences
  isolated in the full application's `ApproxMathOgre.h` adapter;
- standalone input-source and serialized vehicle enum contracts, plus a CTest
  that rejects known Application/OIS/renderer dependency regressions;
- the production differential torque source, checked against its original
  expression order over fixed cases and 100,000 deterministic finite cases;
- the generic production `ThreadPool.h`, executing real queued, joined, and
  parallel task collections without its application-owned worker selector;
- the production point-collision public query and cached bounds use the same
  solver-owned `Vec3`; the value test protects its indexed x/y/z access and a
  dependency guard prevents `Application.h` or `Ogre::` from returning to
  `PointColDetector.h`;
- the generic `RefCountingObjectPtr` ownership header, with AngelScript
  registration isolated in the full application's explicit adapter. A real
  AddRef/Release contract test also compiles `PointColDetector.h` directly;
- the `RefCountingObject` base itself, with the same mutex/refcount/delete
  sequence, a one-function application-thread assertion adapter, and separate
  AngelScript registration. Its zero-count self-deletion is exercised directly;
- the production `SlideNodeMath.cpp` nearest-point kernel, with `SlideNode.h`
  using solver-owned `Vec3`/`SimReal`; fixed and 100,000 deterministic cases
  protect its original float operation order;
- the production `CmdKeyInertia.cpp` runtime state machines, sampling through an
  OGRE-free non-owning curve callback while spline parsing/ownership remains in
  the full application's adapter; 100,000 deterministic command and simple
  inertia steps protect their original operation and state-update order;
- the production dynamic-collision `Triangle` and
  `CartesianToTriangleTransform` headers, now based on solver-owned `Vec3`; the
  local 3×3 inverse retains OGRE 14.5.2's cofactor and multiply order and is
  protected by fixed plus 100,000 deterministic bit-contract cases;
- inter-actor collision resolution receives its owning `ActorManager`
  explicitly; a dependency guard prevents its former `App::`/`Application.h`
  singleton route from returning;
- point-collision actor enumeration, ID lookup, and cached-position refresh also
  receive `ActorManager` explicitly; the detector source no longer imports the
  application/game-context singleton route;
- cross-actor slide-node locking receives `ActorManager` explicitly, keeping its
  attachment filtering, rail selection order and lock timing unchanged;
  `ActorSlideNode.cpp` no longer names `App::`, and a dependency guard keeps that
  route out;
- the force/integration source talks to the application only through adapters:
  `ActorNotify` for outbound diagnostics and queued requests, `ActorAmbient` for
  inbound player-actor identity and analog-input CVars. Both read or push at the
  point of call, so timing is unchanged. `ActorAmbient` also fronts terrain,
  gravity, ground/node collision and event-box access as pass-throughs — the
  physics loop still reads terrain per substep, exactly as before, rather than
  through a hoisted reference. `ActorForcesEuler.cpp` no longer imports the
  console, game-context, terrain or application headers, and contains **no
  `App::` at all** — its sound calls go through the `SOUND_*` macros, which
  already compile to nothing without OpenAL;
- V-102 extends that permanent library gate to the production `Actor.cpp` and
  `ActorManager.cpp` translation units. Application-owned spawn/resource,
  renderer/frame-input, network, script, cache/export and lifecycle bodies are
  excluded only under `TL_SOLVER_STANDALONE`; actor state/link/mass helpers and
  manager lookup/sleep/link/collision/free-force/fixed-step orchestration still
  compile. V-102 established the translation-unit gate; V-104 adds targeted
  runtime reach for the manager core;
- V-103 adds a TLSCENE5 wheel table and reconstructs the production wheel
  pointer graph/counters in the harness actor. `solver_production_wheels` and
  `--wheel-smoke` execute the existing production `CalcWheels` under torque on
  desktop, arm64 hardware, and the x86_64 emulator. The C ABI seed itself
  rejects wheel-bearing descriptors as unsupported instead of silently
  ignoring them;
- V-104's `solver_production_manager` deliberately omits the legacy manager
  lookup stub, force-links the real `ActorManager.cpp`, installs two real
  Actors with owning-manager back-pointers, and runs four fixed substeps through
  `ActorManager::UpdatePhysicsSimulation`. The harness task fan-out is
  sequential and no inter-point detector/world collision objects are installed,
  so this is a runtime-reach gate rather than a concurrency claim;
- V-105 moves the production collision box/cache pools, event table,
  ground-model map, landuse/version state, and complete 2^20-bucket spatial
  hash into OGRE-free `CollisionWorldStorage`. Production `Collisions` inherits
  that base and retains triangle/mesh/resource state. The heap-based
  `solver_collision_world_storage` gate runs on both host compilers and both
  Android development ABIs; it does not yet install a world in the manager
  harness or extract the OGRE triangle/mesh layer;
- V-106 moves `collision_mesh_t` and its vector into the same base using
  `SimVec3`, `SimQuat`, and `SimAxisAlignedBox`. Application mesh bounds cross
  explicitly at load time. This record is diagnostic/source metadata; triangle
  matrices and every collision-response operation remain untouched;
- V-107 moves collision-triangle vertices, finite AABB, ground-model pointer,
  and enabled state into the base. Production retains OGRE forward/reverse
  matrices in a same-index sidecar with an insertion invariant, and keeps the
  original construction, inversion, and four multiplication expressions. The
  gate covers stored values only; it does not claim triangle contact runtime;
- V-108 moves the production 256-entry spatial-hash S-box, mask/height
  initialization, native-byte bucket function, lookup, insertion, and
  max-height update into `CollisionWorldStorage.cpp`. The gate calls the real
  methods and checks bucket cell/tag payloads and height behavior. Collision
  queries/response and manager-harness world installation remain outside it;
- V-109 moves named collision-box lookup, refined/self-rotated containment,
  ground-model lookup, box/triangle removal, event disabling, cache clear, and
  storage accessors into the same implementation. The gate covers nine query
  cases plus both removal paths. Surface/point response and world installation
  remain outside it;
- V-110 moves event filtering and hash-cell broadphase into the standalone
  world, adds that source to the permanent production-loop archive, and
  installs a real event world in `solver_production_manager`. The unchanged
  production `CalcEventBoxes` path emits exactly one enter/classic callback for
  one of two actors over four substeps. Physical node/triangle response remains
  outside the installed harness world;
- V-111 moves physical collision-box lookup, containment, camera output,
  nearest-face normal selection, and `primitiveCollision` force application
  into the standalone world. The direct gate verifies one contact plus force,
  ground-model, and camera outputs. The manager harness adds a physical box
  around actor 42 and records four production node-box contacts while actor
  41's V-110 event result remains unchanged. Production keeps its existing
  triangle selection/response and OGRE matrix sidecar after the box pass;
- V-112 moves the same-index triangle transforms and production node/triangle
  selection/response into the standalone world. `SimMatrix3` aliases the real
  OGRE type in application builds and supplies the audited 14.5.2 cofactor and
  multiply order only in standalone builds. The direct gate verifies one
  triangle contact; the manager gate uses three actors to prove four triangle
  contacts, four box contacts, unchanged event behavior, and an uncontacted
  free-fall control;
- V-113 moves the complete production `collisionCorrect` point query into the
  standalone world while the application wrapper retains AngelScript dispatch.
  Hash traversal, immediate box correction order, event/cache and forced-camera
  behavior, and nearest-triangle projection retain their original sequence. The
  direct gate reports two corrections and one callback identically on MinGW,
  MSVC, Redmi arm64, and emulator x86_64. Ray/surface-height queries and
  point/inter-actor response remain outside the harness;
- V-114 moves `intersectsTris` into the standalone world. The triangle test is
  an operation-for-operation transcription of OGRE 14.5.2's two-sided
  Möller–Trumbore path; application operands remain actual `Ogre::Vector3`
  values through `SimVec3`. The direct gate verifies one hit at parameter 0.5
  and one miss identically on all four environments. Terrain-ray sampling,
  surface-height composition, and point/inter-actor response remain outside;
- V-115 completes the ray/surface query slice. `intersectsTerrain` samples a
  caller-supplied C-style terrain-height function with the original 0.1 m
  stepping, while `getSurfaceHeightBelow` accepts one live-terrain baseline and
  composes box and triangle surfaces in storage. The direct gate reports one
  terrain-ray hit plus three box/triangle/cutoff surface cases identically on
  all four environments. Point/inter-actor response and triangle resource
  construction remain outside;
- V-116 executes the existing production point detector and dynamic collision
  response over three real harness Actors. `solver_point_collision_runtime`
  covers broadphase partner exit/re-entry, same-partner cached-position refresh,
  actor/node indexing, inter mesh/ground state, the intra retry rate, and
  conserved summed force across both response paths. MinGW, MSVC, Redmi arm64,
  and emulator x86_64 print identical output; the host suite is 20/20. Triangle
  resource construction and manager-integrated point response remain outside;
- V-117 moves production triangle and decoded-mesh construction into storage.
  `addCollisionTri` owns transforms, padded bounds, clamped hash registration,
  world bounds, and aligned records. `addCollisionMeshData` consumes flat
  decoded vertex/index arrays and owns original-order triangle generation plus
  mesh counts/ranges/output IDs. The OGRE wrapper is now only a resource decoder.
  The direct gate constructs its real triangle through this API identically on
  all four environments;
- V-118 moves the production physics-task launch out of frame-side application
  code. The manager gate queues its four real substeps through the actual
  dedicated `ThreadPool` worker and joins through `SyncWithSimThread`, retaining
  its exact event/box/triangle/free-fall output on MinGW, MSVC, Redmi arm64, and
  emulator x86_64. This covers task launch/join integration, not race freedom;
- V-119 extracts the physics-owned tail of `Actor::dispose` without moving its
  application call point. `solver_actor_physics_disposal` installs both point
  detectors, a transfer case, axle/wheel differentials, and real solver arrays;
  it holds the required outer intrusive owner, invokes the production method,
  validates the disposed state/counts, and executes the real Actor destructor.
  All four environments print identical output; the host suite is 21/21;
- V-120 makes manager-owned deletion and cleanup standalone. The production
  manager gate prunes cross-Actor FreeForces, removes/reindexes a middle Actor,
  verifies repeated deletion is a no-op, resets simulation state, and executes
  all three real destructors. Application network/script/full-dispose order is
  unchanged; standalone uses only V-119's physics-owned disposal tail;
- V-121 complements the standalone lifetime gates with a full-application
  hardware diagnostic. A zero-default timer queues the existing terrain-unload
  message after live Actor entry; the Redmi returned to the menu in the same
  PID after renderer/script/audio/manager cleanup with zero fault matches;
- opaque world ownership and numeric actor handles;
- flat node/beam input and caller-owned state readback;
- the fixed 0.5 ms timestep, with a caller-supplied catch-up ceiling;
- desktop and Android x86_64 builds from the same sources.

Desktop build and tests:

```powershell
cmake -S android/solver -B build-solver-seed -DCMAKE_BUILD_TYPE=Release
cmake --build build-solver-seed --parallel
ctest --test-dir build-solver-seed --output-on-failure
```

The default is the R-17 reference mode: fast math disabled and FP contraction
off (`/fp:strict` on MSVC). Pass `-DTL_SOLVER_FAST_MATH=ON` to build the
release-style comparison variant. `tl_build_info()` records which mode produced
a trajectory, and a deterministic world request is rejected by a fast build.

Emulator build/run (functional evidence only):

```powershell
android\spike-b\build-and-run.bat emulator-5554
```

After building the default MSVC and Android x86_64 trees, compare their binary
trajectory dumps with:

```powershell
powershell -File android/spike-b/compare-trajectories.ps1 -Steps 2000
```

V-34/V-36/V-40–V-56's result is 237/237 position components bit-identical after 2,000 steps; V-58 adds 528/528 on the real Daf Semi scene.
`compare-fastmath.ps1` reports (but does not bless) divergence between each
compiler's deterministic and fast build. The synthetic random lattice becomes
chaotic quickly, so those long-horizon deltas are a sensitivity measurement,
not a stability verdict or an acceptance tolerance for real vehicles.

Real vehicle data flows end-to-end (V-57–V-62/V-103). The desktop exporter
(`source/main/physics/ActorSceneExport.h`) writes `TLSCENE5` files; the
independent `tlscene_loader.{h,cpp}` here validates and loads them while
retaining TLSCENE1–4 compatibility. Drive it
with:

```powershell
build-solver-msvc\trussline_solver_bench.exe --scene-bench path\to\file.tlscene
powershell -File android/spike-b/compare-trajectories.ps1 -Steps 2000 -Scene path\to\file.tlscene
```

Both bundled vehicles are bit-identical across MSVC and Android/Clang over
2,000 substeps: the Daf Semi (176n/744b/4 wheels, 528/528 components;
2,112/2,112 as a four-instance world via `-Actors 4`, V-60) and the Agora bus
(195n/862b/4 wheels, 585/585, V-61/V-103) — including under the deterministic steering profile
(`-Steer`, V-62), which demonstrably deforms the truss (steered vs idle Daf
differ in 527/528 components). Legacy TLSCENE1/2/3 files still load and
compare identically. That is cross-compiler evidence on a
still-partial kernel, not arm64 or full-solver evidence. Scene files are not
committed (R-21); regenerate per BUILDING-ANDROID.md.

V-59/V-61/V-62 extended the seed kernel beyond the V-14 lower bound: TLSCENE4
carries real per-beam `shortbound`/`longbound`/type/deformation/strength data,
pre-resolved SHOCK1 interpolation targets, a static shocks2/shocks3 rate table
(`tl_shock_desc` — CalcShocks2/3 are pure functions of those values, so no
state machine crosses the ABI), and a hydro table driving a `CalcHydros`
transcription through the production `CmdKeyInertia` runtime (curve-less =
pass-through, which is empirically exact for both bundled vehicles). The
steering control maps to the hydro direction command; substep order is
hydros→beams→nodes, preserving the reference cycle. `calcBeams` transcribes
SHOCK1 bound interpolation, SUPPORTBEAM softening/breakage, expansion
deformation, cab-guarded strength breakage, and both progressive shock-rate
functions including softbump. Neither bundled vehicle uses shocks2/3 or
inertia curves, so those paths are exercised only by the hermetic loader
test's spawn-and-step (R-21 content limitation). The seed still excludes:
CalcCommands, wheels, engine, TRIGGER side effects, detacher groups, buoyancy,
sound. The seed's `MIN_BEAM_LENGTH` was also corrected from 0.00001 to
SimConstants' 0.1.

The production harness, separately, consumes TLSCENE5's fixed 236-byte wheel
records and runs `CalcWheels` itself. Each record carries the even node count,
50 node slots, arm/near-attach/axis references, braking/propulsion modes,
radius, and mass. The loader checks exact size and every reference; the factory
reconstructs four wheels for each bundled vehicle. Engine/differential drive
state and rim metadata remain absent.

The PRODUCTION force loop itself now steps real vehicles in this tree (V-71).
`harness_actor_factory.{h,cpp}` builds a real `RoR::Actor` from a TLSCENE by
inverting the exporter mapping record-for-record, and refuses scenes the file
format cannot faithfully represent (TRIGGER beams, animator hydros, inertia
curves, SHOCK2/3 beams without a shock record). `production_trajectory.cpp`
drives `CalcForcesEulerPrepare`/`CalcForcesEulerCompute`/`CalcBeamsInterActor`
in the same order as `ActorManager::UpdatePhysicsSimulation`, on a flat plane
served by the real extracted `primitiveCollision`
(`source/main/physics/collision/PrimitiveCollision.cpp` - compiled by the
application and this tree alike), and writes solver_bench-compatible TLTRJ01
dumps, so the existing comparison tooling works unchanged:

```powershell
build-solver-msvc\trussline_production_trajectory.exe --trajectory 2000 out.bin scene.tlscene 1 steer
powershell -File android/spike-b/compare-trajectories.ps1 -Steps 2000 -Scene scene.tlscene -Steer -AbsoluteTolerance 0 -HostExecutable build-solver-msvc\trussline_production_trajectory.exe -AndroidExecutable build-solver-seed-android-x86_64\trussline_production_trajectory
```

For the arm64 reference phone (USB or wireless ADB), configure a separate ABI-scoped
tree and acknowledge physical-device use explicitly:

```powershell
cmake -S android/solver -B build-solver-seed-android-arm64-v8a -G Ninja `
  -DCMAKE_TOOLCHAIN_FILE="$env:ANDROID_NDK_HOME\build\cmake\android.toolchain.cmake" `
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 `
  -DCMAKE_BUILD_TYPE=Release -DTL_SOLVER_FAST_MATH=OFF
cmake --build build-solver-seed-android-arm64-v8a --parallel
powershell -File android/spike-b/compare-trajectories.ps1 `
  -Serial XSPJKJYX9DR4MBYD -AllowPhysicalDevice -Steps 2000 `
  -Scene scene.tlscene -Steer -AbsoluteTolerance 0 `
  -HostExecutable build-solver-msvc\trussline_production_trajectory.exe `
  -AndroidExecutable build-solver-seed-android-arm64-v8a\trussline_production_trajectory
```

Both bundled vehicles are bit-identical across MSVC and NDK Clang on x86_64
and arm64 at tolerance 0 over 2,000 substeps, steered and unsteered, after V-71 pinned the
turbulence PRNG draw order in `CalcNodes` (previously unspecified
constructor-argument evaluation order - compiler-dependent behavior in the
shipping game). V-103 repeated all four comparisons with four production
wheels active per vehicle and again found zero mismatches across 2,226
coordinates. Limits: single actor on a flat plane; no landuse, collision or
event boxes, water, engine/differential drive state, commands, triggers, or
rim metadata; per-node friction/surface/volume
coefficients are spawn defaults because TLSCENE does not carry them.

`--benchmark` times that same production loop without trajectory I/O. The
optional substeps-per-frame value controls how often `doUpdate` work runs; 67
models approximately 30 fps while retaining the fixed 2 kHz timestep. V-72
measured 34.9 us/step for the Daf and 39.1 us/step for the Agora on the Redmi
(about 7.0% and 7.8% of one core's 500 us window). These are valid phone
measurements from the narrower pre-wheel V-72 scope; they must not be applied
to V-103 without remeasurement. The harness actor still has no engine,
differentials, landuse/collision/event boxes/water, or several other subsystem
states.
