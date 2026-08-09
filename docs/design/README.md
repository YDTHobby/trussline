# Trussline mobile UI design

**Canonical design source:** Claude Design project *Trussline Mobile Game UI*
(`7d3bf562-6886-4d68-bdac-1ef829208bf4`), file `Trussline UI.dc.html`.
[`ui-mockup.html`](ui-mockup.html) in this directory is a snapshot of that file —
nine 1600x720 frames, switchable, with live steering variants, a mirror toggle,
safe-area guides and three world backdrops (desert day / dusk / night) for
contrast checking.

The mockup is an *interactive reference*, not shipping code. It is HTML; the
game's UI is Dear ImGui drawn in-engine. Everything in it was designed to be
expressible with draw-list primitives — rounded rects, circles, arcs, lines,
triangles, text — with no blur, no drop shadows and no photographic assets.

## Where the tokens actually live

The colour palette, type scale and the canvas mapping are **code**, not prose:
[`source/main/gui/MobileUi.h`](../../source/main/gui/MobileUi.h) carries them as
`MobileUi::Col::*` and `MobileUi::Type::*`, and that header is the source of
truth an implementer should read first. The design document's own token tables
were transcribed into it verbatim.

Two ideas make the geometry portable:

* **Canvas space.** All geometry in the design is authored on a 1600x720 canvas,
  which is exactly the reference device (D-013). `MobileUi::Cx()` maps one canvas
  value onto whatever display is attached, so the design's numbers can be
  transcribed literally instead of re-derived per device.
* **Scale knob.** `ui_mobile_ui_scale` (default 2.2) still drives the ImGui style
  and the font atlas. Style constants are written as `canvas_value * (scale/2.2)`
  so the design is exact at the default and the knob keeps working.

## Implemented (V-133)

* **Real typeface.** The atlas was Dear ImGui's built-in ProggyClean — a *13px
  bitmap* stretched to phone size, which was the larger half of why the UI read
  as dated. `MobileUi::BuildFontAtlas()` now bakes Roboto (Apache-2.0, already
  shipped in `fonts.zip`) at four sizes: body 30, micro 20, title 44, and a
  digits-only numeral face at 88 canvas px. Falls back to the built-in face if
  the font resource is unreachable.
* **Global style.** `MobileUi::ApplyStyle` applies the full palette and the
  radius/spacing scale to every ImGui surface, so windows, menus, settings and
  the T-panel all move together.
* **Frame 1, driving HUD (truck).** Radial steering dial with orbiting thumb,
  track ring, ±45/±90 ticks, hub angle readout and 0.82x/frame self-centring;
  96px round buttons for `G−` / `G+` / `CL` / mode; 136x288 pedal pills with the
  ring and triangle icons; the gear + speed pill with its RPM bar; and the `CMDS`
  drawer toggle with its dot grid.
* **Shared surface recipe.** `MobileUi::Surface` / `SurfaceCircle` implement the
  document's fill + 2px rim + top-edge-only 3px highlight, including the
  `PathArcTo` treatment flagged in its section 14.3. Aircraft, boat and machinery
  overlays route through the same helpers, so they inherit the look even though
  their layouts are not yet on the design grid.
* **Letter-spacing and UTF-8.** `MobileUi::TextTracked*` draws glyph-by-glyph
  with a manual advance (section 14.1) and decodes UTF-8 properly, which the
  degree sign in the steering readout needs.

## Implemented in the second pass (same session)

* **Frame 2** — command sheet: scrim, left-rounded sheet, C1–C12 hold grid,
  seven-action row with hand-drawn geometric icons, close button. Deviations,
  recorded: the sim keeps running (the commands are hold-to-actuate physics, so
  the mock's pause would make every tile inert — chip reads COMMANDS), and a
  small `P` parking-brake button joins the right control group because the old
  utility list it replaced was the only parking-brake access on touch.
* **Frame 3** — the menubar collapses to the hamburger by default, expands to
  the 88px pill with accent-active items and an in-pill X (the mock's separate
  close at x1420 would collide with the CMDS toggle in-sim), and dropdowns sit
  at the design position/width.
* **Frame 4** — vehicle-info window at 200,44 1200x648 with a solid painted
  window face; Stats splits into the structure/drivetrain columns with the
  G-force strip across the bottom.
* **Frame 5** — settings as a fixed window with title row, X close, the
  300-wide left tab rail (Mobile · General · Gameplay · UI · Graphics · Audio)
  and the content column hosting the real tab bodies.
* **Frame 6** — the home page: brand mark + wordmark (dedicated 8-glyph 88px
  face) + version, the five-item nav list (accent Continue with AUTOSAVE meta,
  danger Exit), and the terrain card grid fed by the real mod cache; tapping a
  card loads that terrain directly.
* **Frame 7** — loading screen: flat backdrop, brand, LOADING eyebrow, stage
  name at title size, the 1000x16 bar with right-aligned percent, tip line.
* **Camera** — the chase floor is clamped to an absolute 4–11 band on Android;
  the radius formula was unusable (the Daf reports a 876.977 m bounding radius,
  a real bug worth its own fix) so the truck no longer renders tiny.
* **Cutout adaptation** — the reference device's landscape camera cutout blacks
  out the left ~92px, which the mock's 40px margin could not know; every
  left-anchored surface (hamburger, pill, brand, nav, chip) sits at canvas
  x >= 104 instead. The design's own safe-area list should gain a left inset.

## Not implemented yet

1. **Telemetry rail and vehicle chip** (frame 1 top row) — compass, fuel, temp,
   warning lamps, vehicle name. Additive; needs those values plumbed from the
   sim buffer.
2. **Frame 8 layouts** — aircraft yoke pad, flaps column, ram bank still use the
   pre-design geometry (with the new surface treatment).
3. **Mirroring** — anchors are already movable per class; the design's
   `x' = 444 − (x + w)` child mirroring is not wired to a setting yet.
4. **Tabular figures** (section 14.2) — Roboto's proportional digits can make
   the speed readout jitter by a pixel.
5. **Archivo** — Roboto is what ships; swapping the file in `BuildFontAtlas` is
   the whole change if Archivo gets bundled.
6. **Dropdown row polish** — rows inherit the theme (height ~72px) rather than
   the exact 84px row spec with right-aligned meta text.
