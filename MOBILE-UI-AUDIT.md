# MOBILE-UI-AUDIT.md — Phase 5.5 UI surface inventory

**Living document.** Created 2026-08-03 for [ROADMAP.md](ROADMAP.md) § Phase 5.5 (locked by [DECISIONS.md](DECISIONS.md) D-109). It doubles as the phase's progress tracker: every Android-reachable UI surface appears here with a disposition, and no surface may carry an "unknown".

Companion audits: [MATERIAL-AUDIT.md](MATERIAL-AUDIT.md) (content/licensing), [DEPENDENCIES.md](DEPENDENCIES.md) (licenses).

---

## 1. Why this phase exists

Phase 5.3 (V-125) made the **front-end** touch-first and gave in-sim panels *generic* adaptation — `TouchExtraPadding`, larger `FramePadding`/`ScrollbarSize`/`GrabMinSize` in `GUIManager::SetupImGui`. That is real, and it is the entire extent of the mobile adaptation as of V-127.

Everything else inherits upstream's desktop design: a 1920×1080-or-larger canvas, a mouse with pixel precision, **hover** as a first-class input, and a keyboard. The audit below is source-derived (exact file:line evidence), not impressionistic.

## 2. Reference baseline

Redmi `23106RN0DA`, **1600×720 landscape**, Android 13, arm64-v8a (D-013). Two numbers drive every judgement:

- **720 px of usable height.** Several panels request 550–675 px tall windows *before* any font scaling.
- **13 px default font.** `ImGuiOverlay::createFontTexture` calls `io.Fonts->AddFontDefault()` with no size override and nothing ever sets `io.FontGlobalScale` — so Android renders ImGui's stock 13 px ProggyClean. At phone viewing distance that is the single largest legibility defect in the build.

## 3. Cross-cutting defects (fix once, in the shared layer — not per panel)

| # | Defect | Evidence | Disposition |
|---|---|---|---|
| **X-1** | **No font/DPI scaling whatsoever.** Stock 13 px bitmap font on a 720 px-tall phone panel. | `gui/imgui/OgreImGuiOverlay.cpp:303-304`; no `FontGlobalScale` write anywhere in `source/`. | Shared layer: rasterize the default font at `13 × scale` (crisp, not a stretched bitmap) + `ImGuiStyle::ScaleAllSizes`. |
| **X-2** | **Fixed pixel window sizes** authored for a desktop monitor; several exceed or nearly fill 720 px height, and all of them break once X-1 scales content up. | `GUI_NodeBeamUtils.cpp:43` (600×**675**), `GUI_GameControls.cpp:109` (800×600), `GUI_MultiplayerSelector.cpp:172` (750×400), `GUI_GameSettings.cpp:40` (670×400), `GUI_TextureToolWindow.cpp:41` (…×550), `GUI_LoadingWindow.cpp:96` (500×…), `GUI_GameAbout.cpp:43` (475×…), `GUI_ConsoleWindow.cpp:57,83,98` (`Dummy` 700/720/440 width forcing). | Shared layer: one clamp helper that fits any requested size into the display minus safe margins. |
| **X-3** | **Hover-only information.** 70 `IsItemHovered`/`SetTooltip`/`BeginTooltip` sites — `GUI_TopMenubar.cpp` alone has 46. Touch has no hover state. | 11 files; counts in § 5. | Latching is *accidental* (see X-5), not a design. Convert load-bearing tooltips to tap-to-reveal; accept loss on diagnostics being retired anyway. |
| **X-4** | **The in-sim top menubar opens menus purely on hover** and closes them via a mouse "hoverbox" rectangle. It is the **only** in-sim gateway to savegames, settings, tools, AI and tuning. | `GUI_TopMenubar.cpp:195,207,220,231,241,259,273` open on `ImGui::IsItemHovered()`; `:432,463,531,660,801,1410` maintain `m_open_menu_hoverbox_*`; `:2045` bails on `ImGui::IsMouseDown(1)` (right mouse button — no touch equivalent). | Convert to explicit tap-to-toggle on Android; keep desktop hover behaviour untouched. |
| **X-5** | **Touch position latches.** `AndroidGetTouchState` returns the *last* touch coordinates after release (`g_last_touch_x/y` persist), and the ImGui adapter only updates `io.MousePos` when `has_position`. So whatever was last tapped stays "hovered" forever. | `system/AndroidMain.cpp:1130-1146`; `gui/imgui/OgreImGuiOverlay.cpp:332-333`. | This is what makes X-4 *half*-work today. It also makes hover-reveal panels latch open — see `GUI_VehicleInfoTPanel.cpp:71-72`, which reveals itself from `io.MousePos.x <= MIN_PANEL_WIDTH`. Convert affected panels to explicit state. |

## 4. Disposition legend

- **CONVERT** — touch-first redesign required.
- **ADAPT** — scaling/spacing/scroll fixes from the shared layer suffice; no structural change.
- **RETIRE** — hidden or compiled out on Android. Desktop keeps it. These are developer diagnostics that assume a mouse, a keyboard and a large screen; shipping them broken is worse than not shipping them.
- **DEFER** — belongs to a later phase's own work; do not convert speculatively.

## 5. Surface inventory

Reachability is as of V-127. "Hover" = count of `IsItemHovered`/tooltip sites.

| Surface | Lines | Android reach | Hover | PC-era assumptions | Disposition |
|---|---|---|---|---|---|
| `GUI_GameMainMenu` | 279 | Main menu + in-sim pause | 0 | Full-width buttons sized from `GetTextLineHeight()` — scales correctly with X-1. Hand-rolled keyboard focus wrap is inert on touch. | **ADAPT** |
| `GUI_MainSelector` | 700 | Single Player → terrain, then vehicle | 1 | `DisplaySize/1.4 × /1.2` (proportional — good). 120 px OK/Cancel buttons; `IsKeyPressed(Escape)` as a documented exit path (`:479`). Dense entry list. | **CONVERT** |
| `GUI_GameSettings` | 636 | Main menu → Settings | 2 | 670×400 fixed (X-2). **Nine tabs** on a 1600 px-wide strip. "Render System" tab is meaningless on Android — Vulkan-only is a hard constraint (AGENTS.md 3). "Diagnostic" is developer surface. | **CONVERT** |
| `GUI_TopMenubar` | 2501 | In-sim, always drawn | 46 | X-3 + X-4 in full. Also `ImVec2(250,0)` fixed buttons at `:1100,1118,1249,1334`. Gateway to five diagnostics panels being retired (`:676,688,694,702,708`). | **CONVERT** |
| `GUI_VehicleInfoTPanel` | 1166 | In-sim with a vehicle | 4 | Hover-reveal from raw `io.MousePos.x` (`:71-72`) — latches under X-5. Fixed help-texture window (`:891`). | **CONVERT** |
| `GUI_MobileControls` | 594 | In-sim (touch overlay + drawer) | 0 | Purpose-built for touch in V-125. Reference for the rest. | **ADAPT** (verify under new scale) |
| `GUI_SurveyMap` | 626 | In-sim, Select/`EV_SURVEY_MAP` | 3 | Proportional sizing from `view_size`. Corner-anchored; needs safe-area inset. | **ADAPT** |
| `GUI_ConsoleWindow` | 163 | In-sim via menubar | 4 | `Dummy(700/720/440)` width forcing (X-2); text entry needs the IME bridge; `IsMouseClicked(1)` context use. | **CONVERT** |
| `GUI_GameControls` | 418 | Settings → Controls | 3 | 800×600 fixed (X-2). A keybinding editor — its entire purpose is binding **keyboard** keys. Paddleboat remapping (V-125) is the Android equivalent and already lives in the Mobile tab. | **RETIRE** |
| `GUI_GameAbout` | 146 | Main menu → About | 0 | 475 px fixed width; full-height. Scrolling credits — fine once scaled. | **ADAPT** |
| `GUI_LoadingWindow` | 100 | Both, during loads | 0 | 500 px fixed width (X-2). | **ADAPT** |
| `GUI_MessageBox` | 127 | Both, modal | 0 | Auto-sized; buttons inherit style. | **ADAPT** |
| `GUI_GameChatBox` | 189 | In-sim (messages always visible) | 0 | Sized from content. Chat *entry* is multiplayer-only. | **ADAPT** |
| `GUI_SimPerfStats` | 129 | In-sim, `F` / controller | 0 | 360×80 graph — fits. Developer-facing but cheap and read-only. | **ADAPT** |
| `GUI_DirectionArrow` | 79 | In-sim overlay | 0 | Draw-only, no interaction. | **ADAPT** |
| `GUI_ConsoleView` | 319 | Backing view for console/chat | 0 | Text rendering only; scales with X-1. | **ADAPT** |
| `GUI_MultiplayerSelector` | 399 | Main menu → Multiplayer | 1 | 750×400 fixed (X-2); server table; 200 px Join button. **Multiplayer transport is replaced wholesale in Phase 7** (D-007) and the serverlist CVar is deliberately empty (Phase 0.2). Converting now would be converting a screen whose data model is about to change. | **DEFER → Phase 7** |
| `GUI_MultiplayerClientList` | 333 | In-sim when connected | 1 | Same reasoning. | **DEFER → Phase 7** |
| `GUI_RepositorySelector` | 1852 | Main menu / menubar | 5 | `DisplaySize/1.4`; 100 px buttons; large data table. **RETIRED on Android 2026-08-09 (D-111).** Mod delivery is install-from-file via SAF; there is no in-app repository browser, so this panel has no Android role at all. Previously deferred pending the R-24 TLS decision — that decision (D-110) landed and the browser was cut for separate reasons: the upstream host is behind bot protection that serves a challenge at HTTP 200 (V-150), and a project-operated repository could only carry content with redistribution rights, which is R-21. Hidden, not deleted; desktop keeps it, and D-111's revisit trigger allows it back if a licensed library ever exists. | **DEFER → Phase 8** |
| `GUI_FrictionSettings` | 123 | Menubar → Tools | 2 | Ground-model tuning; dense float fields; `SizeConstraints` up to 1000×1000. Developer diagnostic. | **RETIRE** |
| `GUI_TextureToolWindow` | 151 | Menubar → Tools | 0 | Texture inspector, …×550 fixed. Pure developer tool. | **RETIRE** |
| `GUI_NodeBeamUtils` | 337 | Menubar → Tools | 0 | 600×**675** (X-2, worst offender); 280×25 buttons; live physics tuning sliders. Developer tool, and one that can destabilise the solver. | **RETIRE** |
| `GUI_CollisionsDebug` | 506 | Menubar → Tools | 2 | Collision visualiser. Developer tool. | **RETIRE** |
| `GUI_FlexbodyDebug` | 593 | Menubar → Tools | 0 | Flexbody visualiser; `IsMouseClicked(1)`. Developer tool. | **RETIRE** |
| `GUI_ScriptMonitor` | 169 | Not constructed by `GUIManager` | 0 | Not a `GUIManager` member; unreachable in the Android build. | **N/A — unreachable** |
| `GUI_AngelScriptExamples` | 148 | Not constructed by `GUIManager` | 0 | Same. | **N/A — unreachable** |

### Non-panel surfaces

| Surface | Disposition | Note |
|---|---|---|
| Menu backdrop | **ADAPT** | Code-generated 1×1 dark texture since V-127; resolution-independent. |
| In-sim gauge HUD / dashboard overlays | **ADAPT** | OGRE overlay, not ImGui; verify scale/safe-area separately. Legacy `renderdash` stays isolated (V-79). |
| Mouse cursor management | **RETIRE on Android** | `SetMouseCursorVisibility` / auto-hide-on-idle is meaningless without a pointer. |

### Tally

**26 panels.** CONVERT 5 · ADAPT 10 · RETIRE 6 · DEFER 3 · unreachable 2.

## 6. What was implemented

The layer is [`source/main/gui/MobileUi.h`](source/main/gui/MobileUi.h) / [`.cpp`](source/main/gui/MobileUi.cpp). Every entry point returns the desktop value when disabled, so callers carry no `#ifdef` and desktop behaviour is unchanged by construction.

Two new archived CVars: **`ui_mobile_layout`** (bool; `true` on Android, `false` elsewhere — gates the whole layer so an A/B comparison is one setting) and **`ui_mobile_ui_scale`** (float; `1.75` on Android, `1.0` elsewhere, clamped 1.0–3.0).

| Defect | Fix |
|---|---|
| X-1 | `ImGuiOverlay::createFontTexture` now rasterises the default font at `13 × scale` — a real 23 px atlas, not a stretched 13 px bitmap. `GUIManager::SetupImGui` calls `MobileUi::ApplyStyle`, which runs `ImGuiStyle::ScaleAllSizes(scale)` and then applies floors (scrollbar/grab ≥ 28 px, frame padding ≥ 8×6, `TouchExtraPadding` 10×10 — the last grows the hit rect without moving layout). |
| X-2 | `MobileUi::WindowSize(w, h)` scales the desktop constant then clamps it into the display minus safe insets. Applied to Game settings, About, Loading, Console, Main selector. The selector — the primary Android surface — instead takes the full display minus insets. |
| X-3 | Reduced rather than rewritten: 46 of the 70 hover sites were in the menubar's diagnostics, most of which are now hidden. Remaining tooltips still latch under X-5 rather than being genuinely reachable. **Partially addressed — see § 8.** |
| X-4 | New `TopMenubar::DrawMenuButton` keeps upstream's open-on-hover on desktop and toggles on tap under the phone layout. `ShouldDisplay` no longer requires a pointer resting in the top 50 px — which on a phone hid the *only* in-sim gateway to savegames/settings/tools; menus now close on a tap outside the menubar strip and the open menu's box. |
| X-5 | The T-panel's `MousePos.x <= MIN_PANEL_WIDTH` reveal became an explicit latching tap target on the left edge (tap again to dismiss); taps consumed by the driving overlay never reach it. The startup hint text changes to match. |

Retired on Android (desktop keeps all of them): Friction settings, Texture tool, Collisions debug, Node/Beam utility, FlexBody debug — hidden in the menubar Tools menu — plus the Settings **Diagnostic** and desktop keybinding tabs. The **Render System** tab is compiled out on Android, since arm64 + Vulkan is a hard constraint. V-179's final rail has exactly six user sections: **Controls, Graphics, Audio, Gameplay, Interface, General**. Graphics contains only LOW/MEDIUM/HIGH. Expert render, EFX, replay-buffer, collision-bypass, cache, path and async-physics controls remain in CVars and the desktop UI rather than being deleted or exposed on the phone.

V-185 turns that review into a CI-enforced contract: Graphics has one high-level selector, while Audio/Gameplay/Interface/General expose 4/7/5/3 CVar-backed choices respectively. The verifier rejects an extra quality selector, an unreviewed phone CVar or removal of representative desktop-only controls. Fresh Redmi captures cover the three sections missing from V-179's visual evidence.

Deferred entries are hidden rather than left as dead ends: **Multiplayer** (Phase 7 transport, serverlist CVar empty by design) and **Repository** (needs HTTPS, which Android lacks pending R-24) are dropped from the main menu on Android; the **Controls** entry goes with them, its Android equivalent being Settings → Mobile. The main menu is 4–5 entries on a phone instead of 7–8.

## 7. Progress tracker

| Step | State |
|---|---|
| 5.5.1 inventory + dispositions | ✅ this document |
| 5.5.1 owner review of dispositions | ⏸️ **owner waived 2026-08-03** — "skip the human interaction"; dispositions stand as recorded and remain reversible |
| 5.5.2 shared mobile style layer | ✅ `MobileUi.{h,cpp}` + 2 CVars |
| 5.5.2 per-surface conversion | ✅ all CONVERT/RETIRE/DEFER rows actioned; ADAPT rows inherit the style layer |
| 5.5.3 automated regression | ✅ desktop green · solver 21/21 · arm64 APK inspected · Redmi surfaces captured · driving path intact |
| 5.5.3 human on-device pass | ⏸️ **owner-waived 2026-08-03**; feel, legibility and tap accuracy remain unmeasured |

### Device evidence (Redmi `23106RN0DA`, 1600×720)

| Capture | Shows |
|---|---|
| `docs/evidence/V-128-mobile-ui/V-128-main-menu.png` | 5 entries, fully on-screen, ~85 px targets; Multiplayer/Repository/Controls absent |
| `V-128-settings.png` | exactly 6 tabs, Mobile leading; title bar and close button clear of the system strip |
| `docs/evidence/V-179-quality-settings/graphics-three-tiers.png` | final Graphics page with exactly LOW/MEDIUM/HIGH and no granular or duplicate selector |
| `docs/evidence/V-179-quality-settings/audio-curated.png` | curated phone Audio page: levels, creaks and one spatial-sound switch |
| `docs/evidence/V-185-mobile-settings-contract/gameplay.png` | complete seven-choice Gameplay surface, two unclipped cards |
| `docs/evidence/V-185-mobile-settings-contract/interface.png` | complete five-choice Interface surface, two unclipped cards |
| `docs/evidence/V-185-mobile-settings-contract/general.png` | complete three-choice General surface, two unclipped cards |
| `V-128-insim-menubar.png` | menubar visible by default in-sim alongside the V-125 driving controls |
| `V-128-tools-menu.png` | Tools menu opened by a short tap; none of the five retired diagnostics present |
| `V-128-menu-toggle-closed.png` / `V-128-menu-tap-outside-closed.png` | both close paths |

Driving regression: holding GO logs `touch actions: 220=1.00` on press and clears on release. Zero fatal/ANR/Vulkan/SIGSEGV/SIGABRT matches.

## 8. Known gaps after this pass

Recorded rather than glossed:

- **X-3 is only partly closed.** Tooltips on surfaces that remain (menubar Simulation/Actors/Settings entries, the T-panel) are still hover-authored. They latch under X-5 rather than being properly tap-reachable. Converting each to a tap-to-reveal affordance is follow-up work, not done here.
- **`ui_mobile_ui_scale` needs a restart** to take effect, because the font atlas is built once at overlay init. Live rescaling means rebuilding the atlas mid-session; not attempted.
- **The scale default of 1.75 is reasoned, not measured.** It yields ~23 px text and ~35 px rows (~63 px effective hit height with `TouchExtraPadding`) on the 720 px-tall reference display. Whether that is comfortable at arm's length is exactly the human judgement § 7 leaves open.
- **The gauge/dashboard HUD is an OGRE overlay, not ImGui**, so none of this touches it. Its scaling was not audited.
- **`AreStaticMenusAllowed` still consults hover state** on panels that can latch under X-5, so the menubar can suppress itself after a tap on another window.

## 7. What this audit does not claim

It is a **source-derived** audit. It establishes what the code *does*, not how it *feels*. Legibility at arm's length, tap accuracy, and whether a converted layout is actually pleasant remain human judgements that no amount of source reading substitutes for — they stay open in § 6 regardless of implementation progress.
