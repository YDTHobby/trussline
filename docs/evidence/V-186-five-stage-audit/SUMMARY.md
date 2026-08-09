# V-186 — five-stage graphics/settings completion audit

Date: 2026-08-08

This audit tests the owner's complete five-stage objective against current source, retained physical-device evidence and the current gate evaluator. A stage is marked complete only when every named requirement has direct evidence.

| Stage | Status | Authoritative evidence |
|---|---|---|
| 1. Settings cleanup | **COMPLETE** | V-185 source contract + Redmi captures; V-179 Graphics/Audio captures |
| 2. Post-fix rebaseline | **COMPLETE** | V-179 physical matrix `20260808-203600`; current gate re-evaluation |
| 3. LOW functional parity | **COMPLETE** | `GfxQuality.cpp`; `performance-gates.json`; passing V-179 LOW scenarios |
| 4. MEDIUM/HIGH optimization | **COMPLETE locally** | V-181 auxiliary-shadow A/B and official HIGH capture; V-179 cadence A/B |
| 5. Device/content breadth | **PARTIAL — GPU breadth deferred** | V-179/V-183/V-184 content captures; evaluator reports 1/2 physical GPU families |

## 1. Settings cleanup

`python tools/verification/verify_mobile_settings.py` passes and is wired into Android CI. It verifies:

- exactly one phone-facing Graphics selector backed by the central LOW/MEDIUM/HIGH table;
- the GAME rail is exactly Controls, Graphics, Audio, Gameplay, Interface and General;
- Audio/Gameplay/Interface/General expose exactly 4/7/5/3 CVar-backed choices;
- representative advanced controls still exist in desktop/configuration paths.

V-185 adds physical 1600x720 captures for Gameplay, Interface and General; V-179 already covers Graphics and Audio. No duplicate graphics or control-tier quality selector remains in current source.

## 2. Post-fix rebaseline

The V-179 matrix was captured after the Vulkan swap-image fence ownership fix and directly covers every requested case:

| Required case | Effective fps | Frame p95 / p99 |
|---|---:|---:|
| Terrain only | 29.998 | 34.442 / 35.118 ms |
| Daf | 30.000 | 34.593 / 35.482 ms |
| Agora | 30.030 | 34.222 / 34.650 ms |
| Water + Daf | 29.998 | 34.282 / 35.642 ms |
| MEDIUM shadows + Daf | 30.002 | 34.355 / 34.931 ms |
| 2x Daf | 30.000 | 34.326 / 34.900 ms |
| 4x Daf | 29.998 | 34.155 / 34.704 ms |

Physics-sync p95 remained 0.011–0.013 ms. The old 23.4 ms per-vehicle floor is therefore contradicted for the corrected build/workload, not merely assumed stale.

## 3. LOW functional parity

LOW retains rather than disables the requested functions:

- particles enabled at 25% budget;
- skidmarks enabled at 100 vertices / 4 segments;
- live vehicle cameras enabled at 8 Hz and 0.50 render scale;
- procedural sky, Trussline water and all-vehicle lights retained;
- automatic mesh LOD and the thermal governor retained;
- native output with a 30 fps pacer; DRS remains off because its presentation path is not panel-correct.

`performance-gates.json` requires these exact values, and every required LOW capture passes `config_contract_passed=true`; a faster run with a missing function cannot pass.

## 4. MEDIUM/HIGH optimization

The function-preserving levers requested by the owner are implemented and measured:

- vehicle-camera render targets use per-tier resolution and cadence budgets (LOW 0.50/8 Hz, MEDIUM 0.75/15 Hz, HIGH 1.00/20 Hz);
- reflection cubemaps remain active on HIGH but advance one face every two display frames;
- auxiliary mirrors/cameras/reflections reuse the previous main-camera PSSM maps instead of rebuilding every cascade for every RTT; their normal shadow-receiver path remains enabled;
- main-camera HIGH still refreshes two PSSM cascades every display frame;
- per-vehicle rendering was re-measured with 1/2/4 actors; the corrected build does not justify an invasive per-actor submission rewrite.

V-181's shadow-cache A/B improved vehicle-camera RTT p50 from 8.223 to 5.324 ms and frame p99 from 50.623 to 34.885 ms. The official twenty-second-warm HIGH run retained all features and measured 30.148 fps / 34.940 ms frame p99 on the LOW-class Redmi.

## 5. Device and content breadth

Completed content coverage:

- deterministic non-flat 1025x1025 relief with 180 m vertical range;
- 16-bit 2048x2048 m / 320 m heavy relief with layered normal/specular terrain;
- both legal base vehicles, including the heavier Agora;
- 1, 2 and 4 simultaneous Daf actors;
- water, MEDIUM PSSM and local full-feature HIGH;
- a 268-prop moderate-density culling/submission field.

The current evaluator was rerun against the V-179 and V-181 matrices with the current policy. It reports:

```text
LOW             PASS
MEDIUM          PASS
HIGH            WAIT   no HIGH capture from a physical GPU family distinct from LOW
GPU breadth     WAIT   1/2 physical GPU families
Pre-multiplayer WAIT
```

The missing requirement is exactly one physical Samsung/Qualcomm-class test path with a GPU family distinct from Mali. The owner has explicitly placed hardware acquisition on the backburner. The gate is deferred, not weakened; emulator/SwiftShader evidence cannot satisfy it. Production-art material/vegetation/traffic diversity is also useful future breadth, but is not substituted for the missing physical GPU requirement.

## Audit conclusion

Stages 1–4 are proved complete for the current reference device and legal content. Stage 5's content half is covered; its explicit second-GPU requirement is not. The five-stage goal therefore remains active, and Phase 7 multiplayer remains gated by the unchanged two-family policy.
