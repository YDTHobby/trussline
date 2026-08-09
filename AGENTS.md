# AGENTS.md — Instructions for AI Assistants

This project is a **solo-developer, AI-assisted** native Android (arm64) port of Rigs of Rods. You (the AI agent) are the force multiplier; the human handles what AI is weakest at (GPU driver triage, numerical stability, threading races, netcode/NAT debugging). This file tells you how to work here.

**Read first, in order:** this file → **[HANDOFF.md](HANDOFF.md) (where the project actually is, and what to do next)** → [ROADMAP.md](ROADMAP.md) (current phase + task lists) → [DECISIONS.md](DECISIONS.md) (what's locked, what's open) → [Project Plan.md](Project%20Plan.md) (full research & rationale, when you need the "why").

---

## Project snapshot

- **Project name:** **Trussline** (D-011). Never ship or display the "Rigs of Rods" name or logo — attribution only.
- **What:** Fork of `github.com/RigsOfRods/rigs-of-rods` (C++ / CMake / AngelScript), ported natively to Android arm64-v8a with Vulkan rendering via OGRE 14.x, packaged as a GameActivity (AGDK) app.
- **Upstream base:** master, which pins **OGRE 1.11.6.1**. The 1.11→14.x upgrade is *our* work under the hands-off posture (D-012) and is sequenced **desktop-first** (ROADMAP § 2.0).
- **Reference device:** a single **mid-to-low range** Android phone (D-013) — a harder target than the original plan's midrange baseline. Entry-tier budget is 30 fps at 720p-class. The emulator is for iteration only and produces no valid Gate 1 evidence.
- **Current phase:** Phase 4's remaining human/specialist gates and Phase 5's owner-deferred validation remain open. Phase 3 exit criteria are complete; Spike A passed, while Gate 1 remains formally open for the remaining human release-tolerance/thread review. V-125 completes the AI-owned Phase 5 Android input/UI implementation; V-126 removes Simple2's legacy reference grid; V-127 completes the deferred fork-facing branding audit, removes upstream logo/installer/community-screenshot content and obsolete upstream service/package identities, and verifies clean desktop/APK artifacts plus a Redmi cold launch. Physical-gamepad-only and subjective playtest cycles remain unmeasured. An owner-directed **Phase 5.5 — Mobile UI Conversion Sweep** (D-109, 2026-08-03) sits between Phases 5 and 6; Phase 6 depends on it. V-128 completes its AI implementation: `source/main/gui/MobileUi.{h,cpp}` is the single phone-layout layer — route new UI through it rather than adding per-panel `#ifdef __ANDROID__` constants — and `MOBILE-UI-AUDIT.md` is the living per-surface tracker. **[HANDOFF.md](HANDOFF.md) is authoritative.**
- **Crown jewel:** the node/beam soft-body solver (`Actor` physics) — plain C++ mass-spring-damper, fixed 0.0005 s (2 kHz) symplectic Euler integration. The compiled C-ABI seed is V-33; V-37–V-72 progressively isolate its values, math, ownership, collision helpers, worker pool, adapters and real production force loop. V-101/V-102 remove the last live singleton reach from `Actor.cpp`/`ActorManager.cpp` and make both translation units permanent members of the OGRE-free standalone library gate; V-103 reconstructs real wheel topology and executes production `CalcWheels`; V-104 force-links and executes the manager's fixed-step core across desktop and both Android development ABIs; V-105–V-117 extract collision-world ownership plus hash, box/event queries, triangle/decoded-mesh construction, node box/triangle response, point correction, ray/surface queries, and runtime coverage of the production intra/inter-actor point detector and response. The app path still uses OGRE's exact Matrix3 through the neutral `SimMatrix3` alias. ROADMAP 1.2 Steps 3–5 remain open for broader runtime integration, actor disposal/frame scheduling, engine/commands/triggers, and the remaining ambient-world stubs. The solver survives any strategy pivot; everything else is replaceable.

- **V-118 update:** the production `ActorManager` worker-task launch and common join path now compile and execute in the standalone manager gate on both host compilers and both Android development ABIs. This supersedes the V-117 snapshot's statement that frame scheduling is wholly open. Task launch/join integration is covered; actor disposal and human TSAN/thread-race review remain open.
- **V-119 update:** Actor's physics-owned disposal tail (point detectors, transfer/differentials, solver arrays/counters, and `DISPOSED` transition) is now standalone and lifetime-tested through the real destructor. Mixed script/audio/renderer/rail teardown and manager-vector removal remain application-owned; do not describe V-119 as full Actor deletion coverage.
- **V-120 update:** `ActorManager::DeleteActorInternal` and `CleanUpSimulation` now execute standalone through FreeForce pruning, vector removal/reindexing, reset, and real Actor destruction. Shipping application order is unchanged and still performs network/script/full application disposal. Full renderer/script/audio teardown and human TSAN/thread review remain open.
- **V-121 update:** a zero-default delayed diagnostic now exercises the existing full terrain-unload message on a live Redmi vehicle scene. One bounded production unload returned to the menu in the same PID with zero faults; repeated lifecycle torture, script-held reference cases, and TSAN/thread review remain human work.
- **V-122 update:** the Redmi completed the first 30-minute low-quality Simple2/Daf thermal endurance run at thermal status `none`; the retained final trace tail remained at the 30 fps target and kept `TrussPhysics` on CPU6/7. The human camera/control check failed because framing was extremely zoomed out and the temporary controller map lacks camera recovery and the broader command surface. Thermal endurance for this preset is closed; camera/controller usability, route repeatability, audio, ADPF breadth, lifecycle torture and TSAN remain open.
- **V-125 update:** Android's AI-owned Phase 5 input/UI is complete and MyGUI-free. Keep physical-controller-only completion, control feel, diverse machinery operation and two touch playtest/revise cycles explicitly human/unmeasured; do not reopen Android MyGUI or add a second menu stack around the locked Dear ImGui decision (D-108).
- **V-126 update:** Simple2's former white grid was an explicit `grid` entry in its GPLv3 TOBJ content, not a terrain/Vulkan defect. Keep that declaration removed, keep the updated base-content logical hash pinned, and retain the V-123 all-lights preset whenever terrain presentation changes.

## Hard constraints — never violate, never "temporarily" work around

1. **GPLv3 everywhere.** The fork stays GPLv3 with complete corresponding source published. Never add a dependency without a license check (record it in the dependency license manifest). Never vendor code of unknown license.
2. **No community mod content in the repo or in shipped packages.** RoR community vehicles/terrains/sounds are individually licensed by their creators and generally cannot be redistributed. Only RoR's GPLv3 base content or explicitly-permitted content. When in doubt, it's un-shippable.
3. **arm64-v8a + Vulkan only.** arm64-v8a is the sole *shipping* ABI and the reference phone remains the only source of hardware/Gate 1 evidence. **Operational note (2026-08-01): the wired Redmi is available and is the default deployment target; use serial `XSPJKJYX9DR4MBYD` when both it and the emulator are attached. Pass `-Emulator` only for an explicitly x86_64-scoped functional run.** x86_64 is never a release artifact and never hardware evidence. Note the emulator misleads in *both* directions: AngelScript has a defect there that does not exist on arm64, so an emulator-only failure may not be real, and an emulator-only pass certainly is not proof. Do not add armeabi-v7a, a GLES render path, or any Cg.
   - **Cg is a licensing violation, not just a porting nuisance.** Linking a GPLv3 binary against proprietary Cg breaches the GPL unless the system-library exception applies — and Cg is not a system library on Android, where it does not exist at all. So Cg must be *removed*, never worked around, shimmed, or stubbed-but-linked. If you find Cg-dependent code, eliminating it is the task.
4. **Do not alter physics semantics.** The 2 kHz fixed timestep (`PHYSICS_DT 0.0005f`, `SimConstants.h:20`), the **symplectic (semi-implicit) Euler** integrator (`ActorForcesEuler.cpp:1636-1639`), and force-accumulation order are load-bearing (variable timestep historically caused instability). Optimizations (NEON, threading, batching) must be **tolerance-verified** against the reference behavior, with benchmarks — *not* bit-compared: `-ffast-math` is on in every release config and aarch64 has unconditional FMA, so bit-exact x86↔ARM parity is impossible by construction (R-17). Never "improve" the integrator as a side effect of another task.
   - **Related known hazards, do not reintroduce:** `ApproxMath.h`'s float/int type punning is strict-aliasing UB (R-16) — use `memcpy`, never `*(float*)&i`. The project builds at `-std=c++11`, so `std::bit_cast` is unavailable.
5. **The solver stays behind its C-style API.** No OGRE types, globals, or platform types leaking into the solver boundary. This isolation is the project's pivot insurance — treat boundary erosion as a bug.
6. **Desktop build stays green.** Android work must not break the desktop target. Platform divergence goes behind the platform abstraction layer, not ad-hoc `#ifdef`s scattered through logic.
7. **Distinct branding.** Never introduce "Rigs of Rods" name/logo into fork-facing surfaces (app name, store text, UI). Upstream attribution yes; upstream branding no.
8. **No iOS / Apple App Store work.** GPLv3-incompatible. Don't scaffold for it "just in case."
9. **TBDR rules in rendering code:** no classic deferred/G-buffers, minimize render-target switches, `DONT_CARE` load/store on transient attachments, no SSR/SSAO/DOF-class post.

## Phase discipline

- Work only on the current phase's tasks (plus cross-cutting tracks) unless the human explicitly asks otherwise. In particular: **no multiplayer work before Phase 7, no mod-support work before Phase 8** — the ordering is deliberate risk management.
- Gates are pre-committed. Do not soften exit criteria or renegotiate thresholds after seeing results; report the evidence straight and let the human make the gate call (especially Gate 1's Godot pivot).
- When you finish a roadmap task, check it off in ROADMAP.md. When you discover new work, add it under the right phase/workstream rather than doing it opportunistically.

## Division of labor — know your lane

**You are strong at (do these proactively):** CMake/superbuild/CI authoring, JNI/GameActivity glue, `#ifdef`-layer refactoring, dependency porting, shader translation (Cg→GLSL-ES/RTSS), UI layout code, asset-pipeline scripting, documentation, license manifest upkeep.

**You are weak at (flag for the human, don't fake it):**
- GPU driver bugs and per-device rendering anomalies — you can't see the screen or the device. Produce the diagnostic setup (RenderDoc captures, minimal repros, logging); let the human observe and decide.
- Physics numerical stability judgments — propose changes with verification harnesses attached; never assert stability from reading code.
- Threading/race conditions — write the code defensively, request TSAN runs and human review on every sim→render handoff change.
- Control feel, playtesting, thermal behavior, real-network (LTE/CGNAT) behavior — on-device human territory.

When a task hits your weak zone, say so explicitly and hand over a *prepared* experiment rather than a guess.

## Verification rules

- **Don't trust the plan's unverified facts.** Project Plan.md flags several: upstream OGRE-14/Cg completion status, exact RoRnet send rate, presence of SSE intrinsics in the solver, all performance numbers. Check current reality (upstream repo, actual source) before building on any of them, and record findings in DECISIONS.md.
- **Never invent performance numbers.** Framerate/thermal/CPU figures come from on-device measurement only. If you don't have a measurement, write "unmeasured."
- **Benchmark before and after every optimization.** An optimization without numbers is a refactor with risk.
- **Cite sources when updating docs** — upstream issue/PR numbers, commit hashes, device model + driver version for any device-specific claim.

## Engineering conventions

- **Language/build:** C++ matching upstream's standard and style (naming, formatting, comment density — read neighboring code first). CMake for everything; the Android dependency superbuild is the single source of truth for dependency versions; NDK version is pinned (see DECISIONS.md).
- **Platform abstraction:** desktop/Android divergence lives in dedicated abstraction interfaces (input, filesystem/asset access, lifecycle, audio backend). OIS is compiled out on Android behind the input abstraction — never call OIS from shared code.
- **Upstreamability — optional, not obligatory (D-012):** the fork is hands-off toward upstream; nothing you write needs to be mergeable there, and no task waits on upstream. Still keep Android-specific code structurally separate from engine/dependency work: it costs nothing, keeps a future rebase onto upstream cheap, and preserves the option. Reading and borrowing from upstream's public GPLv3 PRs (#3418, #3380, #3431) is encouraged — hands-off means we don't invest in upstreaming, not that we ignore free reference material.
- **Assets:** every asset transformation (mesh re-encode, ASTC compression, LOD gen) goes through the scripted pipeline — no manually-converted binaries committed without their pipeline recipe.
- **Dependencies:** adding one requires (a) license check into the manifest, (b) superbuild integration with pinned version, (c) an entry in DECISIONS.md if it's architecturally significant.
- **Commits/PRs:** small, single-purpose, desktop-CI-green. Note the roadmap task ID/phase in the message body.

## Documentation duties (every session)

- ROADMAP.md checkboxes reflect reality.
- DECISIONS.md gets an entry for anything locked, reopened, or discovered-to-be-wrong.
- RISKS.md updated when a risk materializes, retires, or changes shape.
- Driver-bug log / device matrix / material audit updated when touched.
- Keep `BUILDING-ANDROID.md` in sync with build changes — the build must be reproducible from docs alone.

## Quick reference — the stack (as decided; see DECISIONS.md for status)

| Concern | Choice |
|---|---|
| Renderer | OGRE 14.x, Vulkan RenderSystem (ogre-next = Gate 1 alternative). Upgrade from upstream's 1.11.6.1 is our own work — desktop first |
| Reference device | One mid-to-low range Android phone (model TBD) + x86_64 emulator for iteration only |
| App shell | GameActivity (AGDK), SurfaceView |
| Frame pacing / thermal | Swappy + ADPF |
| Audio | OpenAL Soft mixing → Oboe/AAudio backend sink |
| Input | GameActivity input buffer + Game Controller library (OIS removed) |
| UI | Hybrid: RmlUi *or* native views for front-end (open) + touch-adapted Dear ImGui in-sim |
| Assets | Play Asset Delivery (Play flavor) / first-run download (FOSS flavor); ASTC + ETC2 fallback |
| Multiplayer (Phase 7) | RoRnet message model over ENet or GameNetworkingSockets (open); dedicated relay servers |
| Min platform | Android 8.0+ (ideally 10+), Vulkan-capable, arm64-v8a |
| Distribution | Google Play + F-Droid + direct APK; **never** Apple App Store |
