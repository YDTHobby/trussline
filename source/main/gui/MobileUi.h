/*
    This source file is part of Rigs of Rods
    Copyright 2013-2020 Petr Ohlidal

    For more information, see http://www.rigsofrods.org/

    Rigs of Rods is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.

    Rigs of Rods is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with Rigs of Rods. If not, see <http://www.gnu.org/licenses/>.
*/

/// @file
/// @brief Shared phone-layout adaptation for the Dear ImGui surfaces (ROADMAP Phase 5.5).
///
/// Upstream's panels were authored for a desktop monitor, a pixel-precise mouse and
/// hover as an input. This is the single place where that is adapted for a phone, so
/// the panels converge on one system instead of accumulating per-panel constants.
/// Every entry point is a no-op returning the desktop value when the layer is off,
/// which is always the case on desktop builds - callers need no `#ifdef`.

#pragma once

#include <imgui.h>

#include <string>

namespace RoR {

class CVar; //!< only ever held by pointer here; see MobileUi::Picker

namespace MobileUi {

/// True when the phone layout is active: Android, and `ui_mobile_layout` not disabled.
bool IsEnabled();

/// Layout and font multiplier; exactly 1.0 when disabled.
float GetScale();

/// Rasterisation height for the Dear ImGui default font, in pixels.
/// The atlas is built once at startup, so changing the scale needs a restart.
float FontSizePixels();

/// Applies the mobile scale and the touch-target minimums. No-op when disabled.
void ApplyStyle(ImGuiStyle& style);

/// Scales a desktop-authored window size, then clamps it into the display minus the
/// safe margins. Pass the original desktop constants; returns them unchanged when disabled.
ImVec2 WindowSize(float desktop_width, float desktop_height);

/// Screen-edge inset for corner-anchored overlays. Zero when disabled.
ImVec2 SafeAreaPadding();

/// Height for a primary action button. Returns 0 when disabled, which Dear ImGui
/// reads as "auto", so `ImVec2(w, MobileUi::ButtonHeight())` is correct on both.
float ButtonHeight();

/// True when menus must open on an explicit tap instead of on hover.
/// Touch has no hover state; see MOBILE-UI-AUDIT.md defect X-4.
bool WantsTapToToggleMenus();

/// True when developer diagnostic surfaces are hidden. They assume a mouse, a
/// keyboard and a large screen; see MOBILE-UI-AUDIT.md - the six RETIRE rows.
bool HidesDeveloperTools();

// ---------------------------------------------------------------------------
// Design system - docs/design/ui-design-tokens.md
//
// Geometry in that document is authored on a 1600x720 canvas, which is exactly
// the reference device (D-013). `Cx()` maps a canvas value onto whatever
// display is actually attached, so the spec's numbers can be transcribed
// literally instead of re-derived per device.
// ---------------------------------------------------------------------------

/// Canvas-to-display factor: 1.0 on a 1600x720 phone.
float CanvasScale();

/// Scales one canvas-space value from the token document to display pixels.
float Cx(float canvas_px);

/// Canvas offset measured from the display's RIGHT edge. `Cx()` has no letterbox
/// offset, so on an aspect wider than 2.222:1 the canvas is height-bound and
/// canvas x1600 is *not* the right edge - anything meant to sit in the corner
/// drifts inward. Corner-anchored surfaces must use this instead.
float CxR(float canvas_px_from_right);

namespace Col {
// Alphas are load-bearing: every surface composites over the live 3D world and
// has to stay readable against bright desert as well as night.
const ImU32 ACCENT          = IM_COL32( 26, 138, 204, 255);
const ImU32 ACCENT_RIM      = IM_COL32(127, 203, 240, 255);
const ImU32 ACCENT_TEXT     = IM_COL32( 85, 182, 232, 255);
const ImU32 ACCENT_WASH     = IM_COL32( 26, 138, 204,  46);
const ImU32 ACCENT_SOFT     = IM_COL32( 26, 138, 204,  77);
const ImU32 SURFACE_PANEL   = IM_COL32( 10,  18,  21, 219);
const ImU32 SURFACE_CONTROL = IM_COL32( 12,  21,  25, 199);
const ImU32 SURFACE_WINDOW  = IM_COL32(  8,  15,  18, 240);
const ImU32 SURFACE_INSET   = IM_COL32(  4,   9,  11, 153);
const ImU32 SURFACE_DISABLED= IM_COL32( 12,  21,  25, 102);
const ImU32 SCRIM_WORLD     = IM_COL32(  4,   9,  11, 184);
const ImU32 TRACK           = IM_COL32( 22,  37,  43, 255);
const ImU32 RIM             = IM_COL32(255, 255, 255,  31);
const ImU32 RIM_TOP         = IM_COL32(255, 255, 255,  36);
const ImU32 RIM_SOFT        = IM_COL32(255, 255, 255,  20);
const ImU32 DIVIDER         = IM_COL32(255, 255, 255,  15);
const ImU32 TEXT_HI         = IM_COL32(234, 242, 245, 255);
const ImU32 TEXT_MID        = IM_COL32(147, 166, 174, 255);
const ImU32 TEXT_LO         = IM_COL32( 91, 110, 118, 255);
const ImU32 TEXT_DISABLED   = IM_COL32( 62,  78,  85, 255);
const ImU32 GOOD            = IM_COL32( 53, 192, 131, 255);
const ImU32 WARN            = IM_COL32(233, 165,  33, 255);
const ImU32 DANGER          = IM_COL32(224,  82,  74, 255);
} // namespace Col

/// Canvas-space type sizes. Pass through `Cx()` before drawing.
namespace Type {
const float SPEED      = 88.f;
const float GEAR       = 70.f;
const float TITLE      = 40.f;
const float MENU_ITEM  = 34.f;
const float BUTTON     = 34.f;
const float BODY       = 30.f;
const float VALUE      = 28.f;
const float LABEL      = 26.f;
const float SUB        = 22.f;
const float MICRO      = 20.f;
const float HINT       = 18.f;
} // namespace Type

/// Builds the real-typeface atlas (Roboto, Apache-2.0, already shipped in
/// `fonts.zip`) at the sizes the token document calls for. Returns false if the
/// font resource is unreachable, leaving the caller to fall back to Dear ImGui's
/// built-in bitmap face.
///
/// Every face is baked at `canvas_px * CanvasScale()`, i.e. at exactly the size
/// `Cx()` will ask for it. Drawing a face at any other size is a straight
/// bitmap rescale of the atlas - `ImFont::RenderText` does not re-rasterise -
/// so a mismatch here is visible as soft or chunky text. Add a face rather than
/// drawing an existing one off-size.
bool BuildFontAtlas();

/// The canvas scale the atlas was last baked at; 0 before the first successful
/// build. Not necessarily the *current* `CanvasScale()` - see below.
float FontAtlasScale();

/// True when the live canvas scale has moved away from what the atlas was baked
/// at, so the backend should rebuild the atlas and its texture.
///
/// This is not a nicety, it is the fix for a device-wide defect. The first build
/// runs from `ImGUIRenderable::initialise()`, long before anything has rendered,
/// and the only display size available there is `OverlayManager`'s - which is
/// assigned in `_queueOverlaysForRendering` and is therefore still 0. The scale
/// fell back to 1.0, so every face was baked for a 1600x720 display and then
/// drawn through `Cx()` at the real one. On the reference device those are the
/// same number and nothing looked wrong; on any other resolution the entire UI
/// was a bitmap rescale of a wrongly-sized atlas.
///
/// Always false when the mobile layer is off, so the desktop atlas - built by
/// `ImGuiOverlay::addFont` rather than here - is never touched.
bool FontAtlasNeedsRebuild();

/// Baked faces. Null before `BuildFontAtlas` succeeds; callers must handle that
/// and pass `nullptr` to Dear ImGui, which then uses the default face.
/// Draw each at the canvas size named here and no other.
ImFont* FontBody();     //!< 30 canvas px - the atlas the UI style uses
ImFont* FontMicro();    //!< 20 canvas px - tracked caps labels
ImFont* FontTitle();    //!< 44 canvas px - window titles, menu entries
ImFont* FontNumeral();  //!< 88 canvas px - the speed readout, digits only
ImFont* FontGear();     //!< 70 canvas px - the gear readout, digits only
ImFont* FontBrand();    //!< 88 canvas px - the TRUSSLINE wordmark's letters only

/// The truss brand mark (design frame 6): two skewed legs, a base and a cross
/// member, drawn with four quads. `size` is the square's edge in display px.
void DrawBrandMark(ImDrawList* dl, const ImVec2& top_left, float size);

/// Fill + rim + top-edge highlight, the one recipe every surface in the design
/// uses. `pressed` swaps the rim for the accent and drops the highlight.
/// Token document section 1, "Rim recipe".
void Surface(ImDrawList* dl, const ImVec2& mn, const ImVec2& mx, float rounding,
             ImU32 fill, bool pressed);

/// Circular form of `Surface`.
void SurfaceCircle(ImDrawList* dl, const ImVec2& center, float radius, ImU32 fill, bool pressed);

/// Dear ImGui has no letter-spacing, and ~20 labels in the design are tracked
/// caps. Draws glyph by glyph with a manual advance (token document 14.1).
void TextTracked(ImDrawList* dl, ImFont* font, float size, const ImVec2& pos,
                 ImU32 col, const char* text, float tracking_em);

/// Width `TextTracked` will occupy, for centring and right-alignment.
float TextTrackedWidth(ImFont* font, float size, const char* text, float tracking_em);

/// Tracked text centred on a point.
void TextTrackedCentered(ImDrawList* dl, ImFont* font, float size, const ImVec2& center,
                         ImU32 col, const char* text, float tracking_em);

// ---------------------------------------------------------------------------
// Settings rows
//
// Stock ImGui widgets are laid out for a mouse: ~73 px rows of which only the
// control itself is a hit target, in one narrow column. These give a phone a
// card of full-width rows where the *whole row* is tappable.
//
// Geometry is canvas-space, but `top_left` is SCREEN space - callers inside a
// scrolling child derive it from `ImGui::GetCursorScreenPos()`, because a raw
// `Cx()` would not scroll with its content.
//
// Every string is drawn at a size some face was baked at; see `BuildFontAtlas`.
// ---------------------------------------------------------------------------

namespace Metric {
const float CARD_W        = 494.f;
const float CARD_RADIUS   = 24.f;
const float CARD_HEADER_H = 60.f;
const float CARD_PAD_X    = 24.f;
const float CARD_PAD_B    = 16.f;
const float CARD_GAP      = 20.f;
const float ROW_H         = 76.f;
const float ROW_H_SUB     = 100.f;
const float ROW_H_SLIDER  = 124.f;
const float ROW_H_SEG     = 148.f;
const float RAIL_W        = 348.f;
const float RAIL_ITEM_H   = 68.f;
const float RAIL_PITCH    = 74.f;
} // namespace Metric

/// A cursor plus a column allocation. Rows append to it; the frame is painted
/// by `CardEnd`, once the accumulated height is finally known.
struct Card
{
    ImDrawList* dl        = nullptr;
    ImVec2      mn;                 //!< screen space
    float       width     = 0.f;    //!< display px
    float       cursor_y  = 0.f;    //!< screen space, top of the next row
    bool        first_row = true;   //!< suppresses the leading inner divider
    bool        has_header = false;
};

Card  CardBegin(ImDrawList* dl, const ImVec2& top_left, float width_canvas, const char* header);

/// Paints fill, rim and header rule. Returns the card's total height in display
/// px, which is what a masonry column cursor advances by.
float CardEnd(Card& card);

// Each returns true when the value changed this frame.
bool RowToggle     (Card& c, const char* id, const char* label, const char* sub, bool* value);
bool RowSegmented  (Card& c, const char* id, const char* label, const char* sub,
                    const char* const* options, int count, int* value);
bool RowSliderInt  (Card& c, const char* id, const char* label, const char* sub,
                    int* value, int v_min, int v_max, const char* value_fmt);
bool RowSliderFloat(Card& c, const char* id, const char* label, const char* sub,
                    float* value, float v_min, float v_max, const char* value_fmt);
/// Right-aligned `meta` plus a chevron. Doubles as the picker trigger, with
/// `meta` set to the current value.
bool RowAction     (Card& c, const char* id, const char* label, const char* sub,
                    const char* meta, bool danger);
/// Read-only. No hit target, no ID.
void RowValue      (Card& c, const char* label, const char* value);
/// Wrapped micro note, for restart warnings and the like.
void RowNote       (Card& c, const char* text);
/// Same, in an explicit colour - `Col::WARN` when the note is a warning the
/// player has to act on rather than background information.
void RowNote       (Card& c, const char* text, ImU32 col);

/// Escape hatch: reserves `height_canvas` inside the card and leaves the ImGui
/// cursor at its top-left, so a not-yet-converted body can render stock widgets
/// there without escaping the card.
void RowRawBegin   (Card& c, const char* id, float height_canvas);
void RowRawEnd     (Card& c);

/// A picker that replaces the content pane rather than opening a popup - the
/// one rule that makes it impossible for anything to escape the surface and
/// overlap it. Returns the chosen index, -1 while open, -2 when dismissed.
int  PickerPane    (ImDrawList* dl, const ImVec2& pane_mn, const ImVec2& pane_mx,
                    const char* title, const char* const* options, int count, int current);

/// An open picker, owned by the surface hosting the rows. A non-null `cvar`
/// means a combo row asked for a full-pane picker instead of rendering inline.
/// Lives here rather than beside the CVar bindings so the menu header does not
/// have to include them - that include runs back through GUIManager and closes
/// a cycle.
struct Picker
{
    CVar*       cvar = nullptr;
    std::string values; //!< copied; the caller's cached string may be rebuilt
    std::string title;
    bool IsOpen() const { return cvar != nullptr; }
    void Close() { cvar = nullptr; values.clear(); title.clear(); }
};

/// Two-column greedy masonry. Each card goes to whichever column is currently
/// shorter, so cards of unequal height interlock rather than leaving one column
/// stranded - which is what makes a two-column settings page stop reading as
/// two ragged lists.
struct CardColumns
{
    ImVec2 origin;          //!< screen space
    float  col_x[2] = {0.f, 0.f};
    float  col_y[2] = {0.f, 0.f};
    float  card_w_canvas = 0.f;
    int    active = -1;     //!< column the open card belongs to
};

CardColumns ColumnsBegin(const ImVec2& origin, float card_w_canvas, float gap_canvas);
/// Opens a card in the shorter column. Pair with `ColumnsCommit`.
Card        ColumnsNext(CardColumns& cols, ImDrawList* dl, const char* header);
/// Closes the card and advances its column.
void        ColumnsCommit(CardColumns& cols, Card& card);
/// Total height used, for the parent's scroll reservation.
float       ColumnsHeight(const CardColumns& cols);

} // namespace MobileUi
} // namespace RoR
