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

#include "MobileUi.h"

#include "Application.h"
#include "CVar.h"

#include <OgreDataStream.h>
#include <OgreException.h>
#include <OgreOverlayManager.h>
#include <OgreResourceGroupManager.h>

#ifdef __ANDROID__
#    include "AndroidMain.h"
#endif

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cmath>
#include <cstring>

namespace RoR {
namespace MobileUi {

#ifdef __ANDROID__

/// Dear ImGui's stock default font height. The upstream panels are all laid out
/// in multiples of it, so it is the natural unit to scale everything from.
static const float BASE_FONT_PIXELS = 13.f;

/// Used before the CVars exist - the font atlas is built early in OGRE overlay
/// setup, and the reference device is a phone either way.
static const float FALLBACK_SCALE = 2.2f;

static const float MIN_SCALE = 1.f;
static const float MAX_SCALE = 3.f;

bool IsEnabled()
{
    // The CVar is absent until `Console::cVarSetupBuiltins` has run; the layer is
    // still wanted at that point, so absence means "on" rather than "off".
    return App::ui_mobile_layout == nullptr || App::ui_mobile_layout->getBool();
}

float GetScale()
{
    if (!IsEnabled())
        return 1.f;
    if (App::ui_mobile_ui_scale == nullptr)
        return FALLBACK_SCALE;
    return std::max(MIN_SCALE, std::min(MAX_SCALE, App::ui_mobile_ui_scale->getFloat()));
}

bool WantsTapToToggleMenus()
{
    return IsEnabled();
}

bool HidesDeveloperTools()
{
    return IsEnabled();
}

#else // !__ANDROID__

bool  IsEnabled()              { return false; }
float GetScale()               { return 1.f; }
bool  WantsTapToToggleMenus()  { return false; }
bool  HidesDeveloperTools()    { return false; }

static const float BASE_FONT_PIXELS = 13.f;

#endif // __ANDROID__

float FontSizePixels()
{
    // Rasterise the atlas at the target height rather than stretching the 13px
    // bitmap - a scaled bitmap font is exactly the blur this phase exists to remove.
    return BASE_FONT_PIXELS * GetScale();
}

// ---------------------------------------------------------------------------
// Design system
// ---------------------------------------------------------------------------

namespace {

/// The token document's authoring canvas, which is also the reference device.
const float CANVAS_W = 1600.f;
const float CANVAS_H = 720.f;

/// `IM_PI` lives in imgui_internal.h, which this layer deliberately does not pull in.
const float PI_F = 3.14159265358979f;

ImFont* g_font_body    = nullptr;
ImFont* g_font_micro   = nullptr;
ImFont* g_font_title   = nullptr;
ImFont* g_font_numeral = nullptr;
ImFont* g_font_gear    = nullptr;
ImFont* g_font_brand   = nullptr;

/// Canvas scale the atlas in `io.Fonts` was baked at; 0 until the first build.
float g_atlas_scale = 0.f;

} // namespace

float CanvasScale()
{
    if (!IsEnabled())
        return 1.f;

    const ImVec2 display = ImGui::GetIO().DisplaySize;
    if (display.x <= 0.f || display.y <= 0.f)
        return 1.f;

    // Fit the canvas without distorting it; the design is one fixed aspect.
    return std::min(display.x / CANVAS_W, display.y / CANVAS_H);
}

float Cx(float canvas_px)
{
    return canvas_px * CanvasScale();
}

float CxR(float canvas_px_from_right)
{
    return ImGui::GetIO().DisplaySize.x - Cx(canvas_px_from_right);
}

ImFont* FontBody()    { return g_font_body; }
ImFont* FontMicro()   { return g_font_micro; }
ImFont* FontTitle()   { return g_font_title; }
ImFont* FontNumeral() { return g_font_numeral; }
ImFont* FontGear()    { return g_font_gear; }
ImFont* FontBrand()   { return g_font_brand; }

void DrawBrandMark(ImDrawList* dl, const ImVec2& tl, float size)
{
    // Proportions from the design: legs skewed to meet near the apex, a base
    // rail, and a cross member at ~46% height. All flat quads.
    const float w = size, h = size;
    const float t = size * 0.075f; // ~4px at the design's 56px mark
    const ImU32 c = Col::TEXT_HI;
    // base rail
    dl->AddRectFilled(ImVec2(tl.x, tl.y + h - t), ImVec2(tl.x + w, tl.y + h), c);
    // left leg: bottom-left toward apex
    dl->AddQuadFilled(ImVec2(tl.x + w * 0.08f, tl.y + h - t), ImVec2(tl.x + w * 0.08f + t, tl.y + h - t),
                      ImVec2(tl.x + w * 0.54f, tl.y), ImVec2(tl.x + w * 0.54f - t, tl.y), c);
    // right leg: bottom-right toward apex
    dl->AddQuadFilled(ImVec2(tl.x + w * 0.92f - t, tl.y + h - t), ImVec2(tl.x + w * 0.92f, tl.y + h - t),
                      ImVec2(tl.x + w * 0.46f + t, tl.y), ImVec2(tl.x + w * 0.46f, tl.y), c);
    // cross member, accent
    dl->AddRectFilled(ImVec2(tl.x + w * 0.11f, tl.y + h * 0.46f),
                      ImVec2(tl.x + w * 0.89f, tl.y + h * 0.46f + t), Col::ACCENT);
}

bool BuildFontAtlas()
{
    if (!IsEnabled())
        return false;

    // Roboto ships already (Apache-2.0, GPLv3-compatible) in `fonts.zip`. The
    // design specifies Archivo; swapping the file here is the whole change if
    // that gets bundled later. What matters now is that this is a real outline
    // face - the built-in ProggyClean is a 13px *bitmap*, and stretching it to
    // phone size is most of why the UI reads as dated.
    Ogre::DataStreamPtr stream;
    try
    {
        stream = Ogre::ResourceGroupManager::getSingleton().openResource(
            "Roboto-Medium.ttf", Ogre::ResourceGroupManager::AUTODETECT_RESOURCE_GROUP_NAME);
    }
    catch (const Ogre::Exception&)
    {
        return false; // Caller falls back to the built-in face.
    }
    if (!stream)
        return false;

    // The font arrives from inside a ZIP, whose stream has no contiguous buffer
    // to point at; pull it into memory once and copy each face from there.
    Ogre::MemoryDataStream data(stream);
    const size_t size = data.size();
    if (size == 0)
        return false;

    ImGuiIO& io = ImGui::GetIO();

    // Baking against the *display* rather than against `ui_mobile_ui_scale` is
    // the point: the draw side is all `Cx()`, which is resolution-derived, so
    // baking from a user preference left the two agreeing only on a 1600x720
    // device at the default scale. Everywhere else the whole design-system
    // layer was a bitmap rescale of the atlas.
    //
    // Two sources, in this order, and the order matters:
    //
    //   1. `io.DisplaySize`, once Dear ImGui has been given one. This is the
    //      number `Cx()` itself reads, so matching it is matching by definition.
    //   2. `OverlayManager`'s viewport, for the very first build - which runs
    //      from `ImGUIRenderable::initialise()` before any frame has rendered.
    //
    // On that first build source 2 is *also* unavailable: `mLastViewportWidth`
    // is only assigned in `_queueOverlaysForRendering`, so it is still 0 and the
    // scale falls through to 1.0. That is correct on the 1600x720 reference
    // device and wrong on every other resolution, which is why the resulting
    // blur went unnoticed for so long. `FontAtlasNeedsRebuild()` is what closes
    // it: once a real DisplaySize exists the atlas is rebuilt against it. The
    // same path re-bakes after a rotation or a window resize.
    float canvas_scale = 1.f;
    {
        const ImVec2 display = io.DisplaySize;
        if (display.x > 0.f && display.y > 0.f)
        {
            canvas_scale = std::min(display.x / CANVAS_W, display.y / CANVAS_H);
        }
        else
        {
            const Ogre::OverlayManager& omgr = Ogre::OverlayManager::getSingleton();
            const float vw = static_cast<float>(omgr.getViewportWidth());
            const float vh = static_cast<float>(omgr.getViewportHeight());
            if (vw > 0.f && vh > 0.f)
                canvas_scale = std::min(vw / CANVAS_W, vh / CANVAS_H);
        }
    }
    g_atlas_scale = canvas_scale;

    // Dear ImGui takes ownership of each buffer and frees it with its own
    // allocator, so every face needs its own IM_ALLOC copy.
    auto add_face = [&](float canvas_px, const ImWchar* ranges) -> ImFont* {
        void* buf = IM_ALLOC(size);
        if (buf == nullptr)
            return nullptr;
        std::memcpy(buf, data.getPtr(), size);
        ImFontConfig cfg;
        cfg.FontDataOwnedByAtlas = true;
        return io.Fonts->AddFontFromMemoryTTF(buf, static_cast<int>(size),
                canvas_px * canvas_scale, &cfg, ranges);
    };

    // Canvas sizes straight from the token document's type table. Each face is
    // drawn at `Cx()` of the same number and at no other size - see the header.
    g_font_body  = add_face(30.f, io.Fonts->GetGlyphRangesDefault());
    g_font_micro = add_face(20.f, io.Fonts->GetGlyphRangesDefault());
    g_font_title = add_face(44.f, io.Fonts->GetGlyphRangesDefault());

    // The 88px face is for readouts only, so it carries digits, sign glyphs and
    // the two gear letters rather than a full Latin set - at that size a full
    // range would dominate the atlas on an entry-tier device.
    static const ImWchar numeral_ranges[] = {
        0x002B, 0x003A, // + , - . / 0-9 :
        0x004E, 0x004E, // N
        0x0052, 0x0052, // R
        0x00B0, 0x00B0, // degree sign, for the steering readout
        0,
    };
    g_font_numeral = add_face(88.f, numeral_ranges);

    // The gear glyph is 70 canvas px, and drawing it from the 88px face cost a
    // 0.795x rescale of a point-sampled atlas - visibly softer than the speed
    // beside it. Twenty more glyphs is a rounding error against a 44px face
    // carrying the whole Latin set.
    g_font_gear = add_face(70.f, numeral_ranges);

    // The wordmark's eight letters at display size; a full Latin face this big
    // would dominate the atlas, eight glyphs cost nothing.
    static const ImWchar brand_ranges[] = {
        0x0045, 0x0045, // E
        0x0049, 0x0049, // I
        0x004C, 0x004C, // L
        0x004E, 0x004E, // N
        0x0052, 0x0055, // R S T U
        0,
    };
    g_font_brand = add_face(88.f, brand_ranges);

    return g_font_body != nullptr;
}

float FontAtlasScale()
{
    return g_atlas_scale;
}

bool FontAtlasNeedsRebuild()
{
    if (!IsEnabled() || g_atlas_scale <= 0.f)
        return false; // Desktop, or nothing baked yet to compare against.

#ifdef __ANDROID__
    // A DRS swapchain resize is not a new logical display. Keep the atlas that
    // was baked at panel resolution and draw it at the smaller Cx() size; that
    // is a normal high-quality minification followed by the compositor's
    // upscale. Rebuilding at every 0.05 step caused a visible atlas corruption
    // on the reference Vulkan driver and paid a large CPU/upload hitch for no
    // additional detail. At render scale 1 this gate is open, so a real panel
    // size/orientation change still gets the device-correct atlas.
    if (RoR::AndroidGetRenderScale() < 0.999f)
        return false;
#endif

    const float live = CanvasScale();
    if (live <= 0.f)
        return false;

    // 1% rather than exact equality: the scale is a ratio of integer pixel
    // counts, and re-baking the whole atlas over a rounding difference would
    // trade one visible defect for a hitch.
    return std::fabs(live - g_atlas_scale) > 0.01f * g_atlas_scale;
}

void Surface(ImDrawList* dl, const ImVec2& mn, const ImVec2& mx, float rounding,
             ImU32 fill, bool pressed)
{
    dl->AddRectFilled(mn, mx, fill, rounding);
    dl->AddRect(mn, mx, pressed ? Col::ACCENT_RIM : Col::RIM, rounding, 0,
                pressed ? Cx(3.f) : Cx(2.f));

    if (pressed)
        return;

    // Top edge only, following the corner arcs - a plain AddRect would ring the
    // whole shape and flatten it (token document 14.3).
    const float r = std::max(rounding, 0.5f);
    dl->PathClear();
    dl->PathArcTo(ImVec2(mn.x + r, mn.y + r), r, PI_F, PI_F * 1.5f, 10);
    dl->PathArcTo(ImVec2(mx.x - r, mn.y + r), r, PI_F * 1.5f, PI_F * 2.f, 10);
    dl->PathStroke(Col::RIM_TOP, 0, Cx(3.f));
}

void SurfaceCircle(ImDrawList* dl, const ImVec2& center, float radius, ImU32 fill, bool pressed)
{
    dl->AddCircleFilled(center, radius, fill, 48);
    dl->AddCircle(center, radius, pressed ? Col::ACCENT_RIM : Col::RIM, 48,
                  pressed ? Cx(3.f) : Cx(2.f));
    if (pressed)
        return;
    dl->PathClear();
    dl->PathArcTo(center, radius - Cx(1.f), PI_F, PI_F * 2.f, 24);
    dl->PathStroke(Col::RIM_TOP, 0, Cx(3.f));
}

namespace {

ImFont* ResolveFont(ImFont* font)
{
    if (font != nullptr)
        return font;
    return ImGui::GetFont();
}

/// Minimal UTF-8 decode. The tracked-text helpers step one *character* at a
/// time, so a byte-wise loop would split the degree sign into two invalid
/// glyphs. Returns bytes consumed.
int DecodeUtf8(const char* s, unsigned int& cp)
{
    const unsigned char c0 = static_cast<unsigned char>(s[0]);
    if (c0 < 0x80)                             { cp = c0; return 1; }
    if ((c0 & 0xE0) == 0xC0 && s[1] != '\0')
    {
        cp = ((c0 & 0x1Fu) << 6) | (static_cast<unsigned char>(s[1]) & 0x3Fu);
        return 2;
    }
    if ((c0 & 0xF0) == 0xE0 && s[1] != '\0' && s[2] != '\0')
    {
        cp = ((c0 & 0x0Fu) << 12) | ((static_cast<unsigned char>(s[1]) & 0x3Fu) << 6) |
             (static_cast<unsigned char>(s[2]) & 0x3Fu);
        return 3;
    }
    if ((c0 & 0xF8) == 0xF0 && s[1] != '\0' && s[2] != '\0' && s[3] != '\0')
    {
        cp = ((c0 & 0x07u) << 18) | ((static_cast<unsigned char>(s[1]) & 0x3Fu) << 12) |
             ((static_cast<unsigned char>(s[2]) & 0x3Fu) << 6) |
             (static_cast<unsigned char>(s[3]) & 0x3Fu);
        return 4;
    }
    cp = c0;
    return 1;
}

float GlyphAdvance(ImFont* font, float size, unsigned int cp)
{
    const ImFontGlyph* g = font->FindGlyph(static_cast<ImWchar>(cp));
    return g != nullptr ? g->AdvanceX * (size / font->FontSize) : size * 0.5f;
}

} // namespace

void TextTracked(ImDrawList* dl, ImFont* font, float size, const ImVec2& pos,
                 ImU32 col, const char* text, float tracking_em)
{
    font = ResolveFont(font);
    if (font == nullptr || text == nullptr)
        return;

    const float tracking = tracking_em * size;
    float x = pos.x;
    for (const char* c = text; *c != '\0'; )
    {
        unsigned int cp = 0;
        const int len = DecodeUtf8(c, cp);
        dl->AddText(font, size, ImVec2(x, pos.y), col, c, c + len);
        x += GlyphAdvance(font, size, cp) + tracking;
        c += len;
    }
}

float TextTrackedWidth(ImFont* font, float size, const char* text, float tracking_em)
{
    font = ResolveFont(font);
    if (font == nullptr || text == nullptr || *text == '\0')
        return 0.f;

    const float tracking = tracking_em * size;
    float w = 0.f;
    for (const char* c = text; *c != '\0'; )
    {
        unsigned int cp = 0;
        const int len = DecodeUtf8(c, cp);
        w += GlyphAdvance(font, size, cp) + tracking;
        c += len;
    }
    return w - tracking; // no trailing gap after the last glyph
}

void TextTrackedCentered(ImDrawList* dl, ImFont* font, float size, const ImVec2& center,
                         ImU32 col, const char* text, float tracking_em)
{
    const float w = TextTrackedWidth(font, size, text, tracking_em);
    TextTracked(dl, font, size, ImVec2(center.x - w * 0.5f, center.y - size * 0.5f),
                col, text, tracking_em);
}

void ApplyStyle(ImGuiStyle& style)
{
    if (!IsEnabled())
        return;

    const float scale = GetScale();
    style.ScaleAllSizes(scale);

    // Scaling alone leaves the interactive geometry proportional to a desktop
    // design. These are floors, not overrides: a larger scale keeps its own values.
    style.ScrollbarSize = std::max(style.ScrollbarSize, 28.f);
    style.GrabMinSize   = std::max(style.GrabMinSize,   28.f);
    style.FramePadding.x = std::max(style.FramePadding.x, 8.f);
    style.FramePadding.y = std::max(style.FramePadding.y, 6.f);

    // Grows the hit rectangle without perturbing layout, so dense upstream lists
    // stay tappable at their authored spacing.
    style.TouchExtraPadding = ImVec2(10.f, 10.f);

    // Visual pass - docs/design/ui-design-tokens.md. Canvas values are quoted
    // straight from that document; `k` re-bases them if the user moves the
    // scale knob off the 2.2 the design was authored at.
    const float k = scale / 2.2f;

    style.WindowRounding    = 32.f * k; // r_2xl
    style.ChildRounding     = 24.f * k; // r_lg
    style.PopupRounding     = 28.f * k; // r_xl
    style.FrameRounding     = 20.f * k; // r_md
    style.GrabRounding      = 20.f * k;
    style.TabRounding       = 16.f * k;
    style.ScrollbarRounding =  4.f * k;
    style.WindowBorderSize  = 0.f;
    style.PopupBorderSize   = 0.f;
    // Unchecked checkboxes and slider tracks are SURFACE_INSET on a dark
    // window; without a frame border they vanish (owner QA pass).
    style.FrameBorderSize   = 1.5f;
    style.WindowPadding     = ImVec2(32.f * k, 24.f * k);
    style.FramePadding      = ImVec2(20.f * k, 16.f * k);
    style.ItemSpacing       = ImVec2(16.f * k, 12.f * k);
    style.ItemInnerSpacing  = ImVec2(12.f * k,  8.f * k);
    style.ScrollbarSize     = std::max(style.ScrollbarSize, 8.f * k);
    style.GrabMinSize       = std::max(style.GrabMinSize,  56.f * k); // slider knob d56

    auto rgba = [](ImU32 c) {
        return ImVec4(((c >> IM_COL32_R_SHIFT) & 0xFF) / 255.f,
                      ((c >> IM_COL32_G_SHIFT) & 0xFF) / 255.f,
                      ((c >> IM_COL32_B_SHIFT) & 0xFF) / 255.f,
                      ((c >> IM_COL32_A_SHIFT) & 0xFF) / 255.f);
    };

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_Text]                 = rgba(Col::TEXT_HI);
    colors[ImGuiCol_TextDisabled]         = rgba(Col::TEXT_LO);
    colors[ImGuiCol_WindowBg]             = rgba(Col::SURFACE_WINDOW);
    colors[ImGuiCol_ChildBg]              = rgba(Col::SURFACE_INSET);
    colors[ImGuiCol_PopupBg]              = rgba(Col::SURFACE_WINDOW);
    colors[ImGuiCol_Border]               = rgba(Col::RIM);
    colors[ImGuiCol_FrameBg]              = rgba(Col::SURFACE_INSET);
    colors[ImGuiCol_FrameBgHovered]       = rgba(Col::ACCENT_WASH);
    colors[ImGuiCol_FrameBgActive]        = rgba(Col::ACCENT);
    colors[ImGuiCol_TitleBg]              = rgba(Col::SURFACE_WINDOW);
    colors[ImGuiCol_TitleBgActive]        = rgba(Col::SURFACE_WINDOW);
    colors[ImGuiCol_TitleBgCollapsed]     = rgba(Col::SURFACE_PANEL);
    colors[ImGuiCol_MenuBarBg]            = rgba(Col::SURFACE_PANEL);
    colors[ImGuiCol_ScrollbarBg]          = rgba(Col::SURFACE_INSET);
    colors[ImGuiCol_ScrollbarGrab]        = rgba(Col::RIM);
    colors[ImGuiCol_ScrollbarGrabHovered] = rgba(Col::ACCENT_WASH);
    colors[ImGuiCol_ScrollbarGrabActive]  = rgba(Col::ACCENT);
    colors[ImGuiCol_CheckMark]            = rgba(Col::ACCENT_RIM);
    colors[ImGuiCol_SliderGrab]           = rgba(Col::ACCENT);
    colors[ImGuiCol_SliderGrabActive]     = rgba(Col::ACCENT_RIM);
    colors[ImGuiCol_Button]               = rgba(Col::SURFACE_CONTROL);
    colors[ImGuiCol_ButtonHovered]        = rgba(Col::ACCENT_WASH);
    colors[ImGuiCol_ButtonActive]         = rgba(Col::ACCENT);
    colors[ImGuiCol_Header]               = rgba(Col::ACCENT_WASH);
    colors[ImGuiCol_HeaderHovered]        = rgba(Col::ACCENT_WASH);
    colors[ImGuiCol_HeaderActive]         = rgba(Col::ACCENT);
    colors[ImGuiCol_Separator]            = rgba(Col::DIVIDER);
    colors[ImGuiCol_SeparatorHovered]     = rgba(Col::ACCENT);
    colors[ImGuiCol_SeparatorActive]      = rgba(Col::ACCENT_RIM);
    colors[ImGuiCol_Tab]                  = rgba(Col::SURFACE_CONTROL);
    colors[ImGuiCol_TabHovered]           = rgba(Col::ACCENT_WASH);
    colors[ImGuiCol_TabActive]            = rgba(Col::ACCENT);
    colors[ImGuiCol_TabUnfocused]         = rgba(Col::SURFACE_CONTROL);
    colors[ImGuiCol_TabUnfocusedActive]   = rgba(Col::ACCENT_WASH);
    colors[ImGuiCol_PlotHistogram]        = rgba(Col::ACCENT);
    colors[ImGuiCol_PlotLines]            = rgba(Col::ACCENT_TEXT);
    colors[ImGuiCol_TextSelectedBg]       = rgba(Col::ACCENT_WASH);
}

ImVec2 WindowSize(float desktop_width, float desktop_height)
{
    if (!IsEnabled())
        return ImVec2(desktop_width, desktop_height);

    const float scale = GetScale();
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const ImVec2 margin = SafeAreaPadding();

    ImVec2 out(desktop_width * scale, desktop_height * scale);
    if (display.x > 0.f)
        out.x = std::min(out.x, display.x - (margin.x * 2.f));
    if (display.y > 0.f)
        out.y = std::min(out.y, display.y - (margin.y * 2.f));
    return out;
}

ImVec2 SafeAreaPadding()
{
    if (!IsEnabled())
        return ImVec2(0.f, 0.f);

    // Vertical is the larger inset. The app surface runs edge-to-edge underneath
    // the system status strip, which is opaque, so anything in the top band is
    // simply invisible - on the reference device that swallowed a window's title
    // bar and with it the only close button. 40dp-ish clears the strip measured
    // on the Redmi. This is a conservative constant, not a real WindowInsets
    // query; deriving the true inset belongs with the immersive/edge-to-edge item.
    const float scale = GetScale();
    return ImVec2(16.f * scale, 40.f * scale);
}

float ButtonHeight()
{
    if (!IsEnabled())
        return 0.f; // Dear ImGui reads 0 as "auto"; desktop keeps its own metrics.

    return 44.f * GetScale();
}

// ---------------------------------------------------------------------------
// Settings rows
// ---------------------------------------------------------------------------

namespace {

float Clamp01(float v)
{
    return v < 0.f ? 0.f : (v > 1.f ? 1.f : v);
}

/// The hit target is the whole row, not the control sitting in it - a 96px
/// switch is a decoration you can also hit, not the only place that works.
bool RowHit(Card& c, const char* id, float height, ImVec2* out_mn, ImVec2* out_mx,
        bool* out_active)
{
    const ImVec2 mn(c.mn.x, c.cursor_y);
    ImGui::SetCursorScreenPos(mn);
    ImGui::PushID(id);
    const bool pressed = ImGui::InvisibleButton("##row", ImVec2(c.width, height));
    if (out_active != nullptr)
        *out_active = ImGui::IsItemActive();
    ImGui::PopID();
    if (out_mn != nullptr) *out_mn = mn;
    if (out_mx != nullptr) *out_mx = ImVec2(c.mn.x + c.width, c.cursor_y + height);
    return pressed;
}

void RowDivider(Card& c)
{
    if (c.first_row)
    {
        c.first_row = false;
        return;
    }
    c.dl->AddLine(ImVec2(c.mn.x + Cx(Metric::CARD_PAD_X), c.cursor_y),
                  ImVec2(c.mn.x + c.width - Cx(Metric::CARD_PAD_X), c.cursor_y),
                  Col::DIVIDER, Cx(1.5f));
}

/// `reserve_right` is the width the row's control occupies. Text is wrapped and
/// clipped to what is left, so a long sub-label cannot run underneath a switch.
void RowLabel(Card& c, const ImVec2& mn, float height, const char* label, const char* sub,
        ImU32 col, float reserve_right)
{
    const float x = mn.x + Cx(Metric::CARD_PAD_X);
    const float right = mn.x + c.width - Cx(Metric::CARD_PAD_X) - reserve_right;
    const float wrap = (right > x) ? (right - x) : 1.f;

    c.dl->PushClipRect(ImVec2(x, mn.y), ImVec2(right, mn.y + height), true);
    if (sub != nullptr && sub[0] != '\0')
    {
        c.dl->AddText(FontBody(), Cx(30.f), ImVec2(x, mn.y + Cx(16.f)), col, label);
        c.dl->AddText(FontMicro(), Cx(20.f), ImVec2(x, mn.y + Cx(58.f)), Col::TEXT_MID, sub,
                nullptr, wrap);
    }
    else
    {
        c.dl->AddText(FontBody(), Cx(30.f), ImVec2(x, mn.y + (height - Cx(30.f)) * 0.5f), col,
                label, nullptr, wrap);
    }
    c.dl->PopClipRect();
}

/// Height a row needs once its sub-label has been wrapped into the space the
/// control leaves. Without this a two-line sub silently overruns the divider.
float RowNeededHeight(const Card& c, const char* sub, float reserve_right, float base_h)
{
    if (sub == nullptr || sub[0] == '\0')
    {
        return base_h;
    }
    ImFont* face = (FontMicro() != nullptr) ? FontMicro() : ImGui::GetFont();
    const float wrap = c.width - Cx(Metric::CARD_PAD_X) * 2.f - reserve_right;
    const ImVec2 sz = face->CalcTextSizeA(Cx(20.f), FLT_MAX, (wrap > 1.f) ? wrap : 1.f, sub);
    const float needed = Cx(58.f) + sz.y + Cx(18.f);
    return (needed > base_h) ? needed : base_h;
}

/// Right-aligned value chip. Returns its left edge, so a chevron can sit clear.
float RowChip(Card& c, const ImVec2& mn, const ImVec2& mx, float height, const char* text,
        float right_inset)
{
    const float w = Cx(140.f);
    const float h = Cx(46.f);
    const ImVec2 chip_mx(mx.x - right_inset, mn.y + (height + h) * 0.5f);
    const ImVec2 chip_mn(chip_mx.x - w, chip_mx.y - h);
    c.dl->AddRectFilled(chip_mn, chip_mx, Col::SURFACE_INSET, Cx(16.f));
    c.dl->AddRect(chip_mn, chip_mx, Col::RIM, Cx(16.f), 0, Cx(2.f));
    const float tw = TextTrackedWidth(FontBody(), Cx(30.f), text, 0.f);
    c.dl->AddText(FontBody(), Cx(30.f),
            ImVec2((chip_mn.x + chip_mx.x - tw) * 0.5f, chip_mx.y - h * 0.5f - Cx(15.f)),
            Col::TEXT_HI, text);
    return chip_mn.x;
}

void RowChevron(Card& c, const ImVec2& mx, float centre_y)
{
    const float x = mx.x - Cx(34.f);
    const float r = Cx(9.f);
    c.dl->AddLine(ImVec2(x - r, centre_y - r), ImVec2(x, centre_y), Col::TEXT_LO, Cx(4.f));
    c.dl->AddLine(ImVec2(x, centre_y), ImVec2(x - r, centre_y + r), Col::TEXT_LO, Cx(4.f));
}

} // namespace

Card CardBegin(ImDrawList* dl, const ImVec2& top_left, float width_canvas, const char* header)
{
    Card c;
    c.dl = dl;
    c.mn = top_left;
    c.width = Cx(width_canvas);
    c.cursor_y = top_left.y;
    c.first_row = true;
    c.has_header = (header != nullptr && header[0] != '\0');

    // The frame has to sit *under* content whose height is not known until the
    // rows have been added, so content goes to a foreground channel and CardEnd
    // fills the background one. Cards never nest, so one split per card is safe.
    dl->ChannelsSplit(2);
    dl->ChannelsSetCurrent(1);

    if (c.has_header)
    {
        TextTracked(dl, FontMicro(), Cx(20.f),
                ImVec2(top_left.x + Cx(Metric::CARD_PAD_X), top_left.y + Cx(20.f)),
                Col::TEXT_MID, header, 0.16f);
        dl->AddLine(ImVec2(top_left.x + Cx(Metric::CARD_PAD_X), top_left.y + Cx(56.f)),
                    ImVec2(top_left.x + c.width - Cx(Metric::CARD_PAD_X), top_left.y + Cx(56.f)),
                    Col::DIVIDER, Cx(2.f));
        c.cursor_y += Cx(Metric::CARD_HEADER_H);
    }
    else
    {
        c.cursor_y += Cx(Metric::CARD_PAD_B);
    }
    return c;
}

float CardEnd(Card& c)
{
    c.cursor_y += Cx(Metric::CARD_PAD_B);
    c.dl->ChannelsSetCurrent(0);
    Surface(c.dl, c.mn, ImVec2(c.mn.x + c.width, c.cursor_y), Cx(Metric::CARD_RADIUS),
            Col::SURFACE_PANEL, false);
    c.dl->ChannelsMerge();
    return c.cursor_y - c.mn.y;
}

bool RowToggle(Card& c, const char* id, const char* label, const char* sub, bool* value)
{
    const float h = RowNeededHeight(c, sub, Cx(112.f),
            Cx((sub != nullptr && sub[0] != '\0') ? Metric::ROW_H_SUB : Metric::ROW_H));
    RowDivider(c);
    ImVec2 mn, mx;
    const bool pressed = RowHit(c, id, h, &mn, &mx, nullptr);
    if (pressed && value != nullptr)
        *value = !*value;

    RowLabel(c, mn, h, label, sub, Col::TEXT_HI, Cx(112.f)); // switch + gap

    const float sw = Cx(96.f);
    const float sh = Cx(52.f);
    const ImVec2 s_mn(mx.x - Cx(Metric::CARD_PAD_X) - sw, mn.y + (h - sh) * 0.5f);
    const ImVec2 s_mx(s_mn.x + sw, s_mn.y + sh);
    const bool on = (value != nullptr && *value);
    c.dl->AddRectFilled(s_mn, s_mx, on ? Col::ACCENT : Col::TRACK, sh * 0.5f);
    c.dl->AddRect(s_mn, s_mx, Col::RIM, sh * 0.5f, 0, Cx(2.f));
    c.dl->AddCircleFilled(ImVec2(on ? (s_mx.x - Cx(26.f)) : (s_mn.x + Cx(26.f)),
            (s_mn.y + s_mx.y) * 0.5f), Cx(20.f), Col::TEXT_HI, 24);

    c.cursor_y += h;
    return pressed;
}

bool RowSegmented(Card& c, const char* id, const char* label, const char* sub,
        const char* const* options, int count, int* value)
{
    const float label_h = RowNeededHeight(c, sub, 0.f, Cx(Metric::ROW_H));
    const float h = label_h + Cx(Metric::ROW_H_SEG - Metric::ROW_H);
    RowDivider(c);
    ImVec2 mn, mx;
    RowHit(c, id, label_h, &mn, &mx, nullptr); // label block only; segments hit below
    RowLabel(c, mn, label_h, label, sub, Col::TEXT_HI, 0.f);

    bool changed = false;
    if (count > 0)
    {
        const float strip_x0 = mn.x + Cx(Metric::CARD_PAD_X);
        const float strip_x1 = mx.x - Cx(Metric::CARD_PAD_X);
        const float seg_w = (strip_x1 - strip_x0) / static_cast<float>(count);
        const float seg_y = mn.y + label_h + Cx(8.f);
        const float seg_h = Cx(60.f);
        for (int i = 0; i < count; ++i)
        {
            const ImVec2 s_mn(strip_x0 + seg_w * i, seg_y);
            const ImVec2 s_mx(s_mn.x + seg_w, seg_y + seg_h);
            ImGui::SetCursorScreenPos(s_mn);
            ImGui::PushID(id);
            ImGui::PushID(i);
            const bool hit = ImGui::InvisibleButton("##seg", ImVec2(seg_w, seg_h));
            ImGui::PopID();
            ImGui::PopID();
            if (hit && value != nullptr && *value != i)
            {
                *value = i;
                changed = true;
            }
            const bool active = (value != nullptr && *value == i);
            c.dl->AddRectFilled(ImVec2(s_mn.x + Cx(3.f), s_mn.y), ImVec2(s_mx.x - Cx(3.f), s_mx.y),
                    active ? Col::ACCENT : IM_COL32(255, 255, 255, 8), Cx(18.f));
            const float tw = TextTrackedWidth(FontMicro(), Cx(20.f), options[i], 0.08f);
            TextTracked(c.dl, FontMicro(), Cx(20.f),
                    ImVec2((s_mn.x + s_mx.x - tw) * 0.5f, seg_y + (seg_h - Cx(20.f)) * 0.5f),
                    active ? Col::TEXT_HI : Col::TEXT_MID, options[i], 0.08f);
        }
    }

    c.cursor_y += h;
    return changed;
}

bool RowSliderFloat(Card& c, const char* id, const char* label, const char* sub,
        float* value, float v_min, float v_max, const char* value_fmt)
{
    const float h = Cx(Metric::ROW_H_SLIDER);
    RowDivider(c);
    ImVec2 mn, mx;
    bool active = false;
    RowHit(c, id, h, &mn, &mx, &active);
    RowLabel(c, mn, Cx(Metric::ROW_H), label, sub, Col::TEXT_HI, Cx(156.f)); // value chip

    const float tx0 = mn.x + Cx(Metric::CARD_PAD_X) + Cx(22.f);
    const float tx1 = mx.x - Cx(Metric::CARD_PAD_X) - Cx(22.f);
    const float ty = mn.y + Cx(96.f);

    bool changed = false;
    if (active && value != nullptr && tx1 > tx0)
    {
        const float t = Clamp01((ImGui::GetIO().MousePos.x - tx0) / (tx1 - tx0));
        const float nv = v_min + t * (v_max - v_min);
        if (nv != *value)
        {
            *value = nv;
            changed = true;
        }
    }

    const float frac = (value != nullptr && v_max > v_min)
            ? Clamp01((*value - v_min) / (v_max - v_min)) : 0.f;
    c.dl->AddRectFilled(ImVec2(tx0, ty - Cx(5.f)), ImVec2(tx1, ty + Cx(5.f)), Col::TRACK, Cx(5.f));
    if (frac > 0.f)
    {
        c.dl->AddRectFilled(ImVec2(tx0, ty - Cx(5.f)),
                ImVec2(tx0 + (tx1 - tx0) * frac, ty + Cx(5.f)), Col::ACCENT, Cx(5.f));
    }
    const ImVec2 knob(tx0 + (tx1 - tx0) * frac, ty);
    SurfaceCircle(c.dl, knob, Cx(22.f), Col::SURFACE_CONTROL, false);
    c.dl->AddCircleFilled(knob, Cx(6.f), Col::ACCENT, 16);

    char buf[64];
    std::snprintf(buf, sizeof(buf), (value_fmt != nullptr) ? value_fmt : "%.2f",
            (value != nullptr) ? *value : 0.f);
    RowChip(c, mn, mx, Cx(Metric::ROW_H), buf, Cx(Metric::CARD_PAD_X));

    c.cursor_y += h;
    return changed;
}

bool RowSliderInt(Card& c, const char* id, const char* label, const char* sub,
        int* value, int v_min, int v_max, const char* value_fmt)
{
    float f = (value != nullptr) ? static_cast<float>(*value) : 0.f;
    char buf[64];
    std::snprintf(buf, sizeof(buf), (value_fmt != nullptr) ? value_fmt : "%d",
            (value != nullptr) ? *value : 0);

    // Reuse the float row's geometry, but format and store an integer.
    const float h = Cx(Metric::ROW_H_SLIDER);
    RowDivider(c);
    ImVec2 mn, mx;
    bool active = false;
    RowHit(c, id, h, &mn, &mx, &active);
    RowLabel(c, mn, Cx(Metric::ROW_H), label, sub, Col::TEXT_HI, Cx(156.f)); // value chip

    const float tx0 = mn.x + Cx(Metric::CARD_PAD_X) + Cx(22.f);
    const float tx1 = mx.x - Cx(Metric::CARD_PAD_X) - Cx(22.f);
    const float ty = mn.y + Cx(96.f);

    bool changed = false;
    if (active && value != nullptr && tx1 > tx0 && v_max > v_min)
    {
        const float t = Clamp01((ImGui::GetIO().MousePos.x - tx0) / (tx1 - tx0));
        const int nv = v_min + static_cast<int>(t * static_cast<float>(v_max - v_min) + 0.5f);
        if (nv != *value)
        {
            *value = nv;
            changed = true;
            std::snprintf(buf, sizeof(buf), (value_fmt != nullptr) ? value_fmt : "%d", nv);
        }
        f = static_cast<float>(nv);
    }

    const float frac = (v_max > v_min) ? Clamp01((f - v_min) / static_cast<float>(v_max - v_min)) : 0.f;
    c.dl->AddRectFilled(ImVec2(tx0, ty - Cx(5.f)), ImVec2(tx1, ty + Cx(5.f)), Col::TRACK, Cx(5.f));
    if (frac > 0.f)
    {
        c.dl->AddRectFilled(ImVec2(tx0, ty - Cx(5.f)),
                ImVec2(tx0 + (tx1 - tx0) * frac, ty + Cx(5.f)), Col::ACCENT, Cx(5.f));
    }
    const ImVec2 knob(tx0 + (tx1 - tx0) * frac, ty);
    SurfaceCircle(c.dl, knob, Cx(22.f), Col::SURFACE_CONTROL, false);
    c.dl->AddCircleFilled(knob, Cx(6.f), Col::ACCENT, 16);

    RowChip(c, mn, mx, Cx(Metric::ROW_H), buf, Cx(Metric::CARD_PAD_X));

    c.cursor_y += h;
    return changed;
}

bool RowAction(Card& c, const char* id, const char* label, const char* sub, const char* meta,
        bool danger)
{
    const float h = RowNeededHeight(c, sub, Cx(210.f),
            Cx((sub != nullptr && sub[0] != '\0') ? Metric::ROW_H_SUB : Metric::ROW_H));
    RowDivider(c);
    ImVec2 mn, mx;
    const bool pressed = RowHit(c, id, h, &mn, &mx, nullptr);

    RowLabel(c, mn, h, label, sub, danger ? Col::DANGER : Col::TEXT_HI, Cx(210.f)); // meta + chevron
    RowChevron(c, mx, mn.y + h * 0.5f);
    if (meta != nullptr && meta[0] != '\0')
    {
        const float tw = TextTrackedWidth(FontBody(), Cx(30.f), meta, 0.f);
        c.dl->AddText(FontBody(), Cx(30.f),
                ImVec2(mx.x - Cx(60.f) - tw, mn.y + (h - Cx(30.f)) * 0.5f), Col::TEXT_MID, meta);
    }

    c.cursor_y += h;
    return pressed;
}

void RowValue(Card& c, const char* label, const char* value)
{
    const float h = Cx(Metric::ROW_H);
    RowDivider(c);
    const ImVec2 mn(c.mn.x, c.cursor_y);
    const ImVec2 mx(c.mn.x + c.width, c.cursor_y + h);
    RowLabel(c, mn, h, label, nullptr, Col::TEXT_MID, Cx(220.f)); // right-aligned value
    if (value != nullptr && value[0] != '\0')
    {
        const float tw = TextTrackedWidth(FontBody(), Cx(30.f), value, 0.f);
        c.dl->AddText(FontBody(), Cx(30.f),
                ImVec2(mx.x - Cx(Metric::CARD_PAD_X) - tw, mn.y + (h - Cx(30.f)) * 0.5f),
                Col::TEXT_HI, value);
    }
    c.cursor_y += h;
}

void RowNote(Card& c, const char* text, ImU32 col)
{
    RowDivider(c);
    const float wrap = c.width - Cx(Metric::CARD_PAD_X) * 2.f;
    const ImVec2 pos(c.mn.x + Cx(Metric::CARD_PAD_X), c.cursor_y + Cx(14.f));
    // Falls back to the current face: BuildFontAtlas can legitimately fail if
    // fonts.zip is not mounted, and a note is not worth a null deref.
    ImFont* face = (FontMicro() != nullptr) ? FontMicro() : ImGui::GetFont();
    c.dl->AddText(face, Cx(20.f), pos, col, text, nullptr, wrap);
    const ImVec2 size = face->CalcTextSizeA(Cx(20.f), FLT_MAX, wrap, text);
    c.cursor_y += size.y + Cx(28.f);
}

void RowNote(Card& c, const char* text)
{
    RowNote(c, text, Col::TEXT_LO);
}

void RowRawBegin(Card& c, const char* id, float height_canvas)
{
    RowDivider(c);
    ImGui::PushID(id);
    ImGui::SetCursorScreenPos(ImVec2(c.mn.x + Cx(Metric::CARD_PAD_X), c.cursor_y + Cx(12.f)));
    ImGui::BeginGroup();
    ImGui::PushItemWidth(c.width - Cx(Metric::CARD_PAD_X) * 2.f - Cx(180.f));
    c.cursor_y += Cx(height_canvas);
}

void RowRawEnd(Card& c)
{
    ImGui::PopItemWidth();
    ImGui::EndGroup();
    ImGui::PopID();
    (void)c;
}

CardColumns ColumnsBegin(const ImVec2& origin, float card_w_canvas, float gap_canvas)
{
    CardColumns c;
    c.origin = origin;
    c.card_w_canvas = card_w_canvas;
    c.col_x[0] = origin.x;
    c.col_x[1] = origin.x + Cx(card_w_canvas + gap_canvas);
    c.col_y[0] = origin.y;
    c.col_y[1] = origin.y;
    c.active = -1;
    return c;
}

Card ColumnsNext(CardColumns& cols, ImDrawList* dl, const char* header)
{
    cols.active = (cols.col_y[0] <= cols.col_y[1]) ? 0 : 1;
    return CardBegin(dl, ImVec2(cols.col_x[cols.active], cols.col_y[cols.active]),
            cols.card_w_canvas, header);
}

void ColumnsCommit(CardColumns& cols, Card& card)
{
    const float h = CardEnd(card);
    if (cols.active >= 0)
    {
        cols.col_y[cols.active] += h + Cx(Metric::CARD_GAP);
    }
    cols.active = -1;
}

float ColumnsHeight(const CardColumns& cols)
{
    const float bottom = (cols.col_y[0] > cols.col_y[1]) ? cols.col_y[0] : cols.col_y[1];
    return bottom - cols.origin.y;
}

int PickerPane(ImDrawList* dl, const ImVec2& pane_mn, const ImVec2& pane_mx, const char* title,
        const char* const* options, int count, int current)
{
    Surface(dl, pane_mn, pane_mx, Cx(Metric::CARD_RADIUS), Col::SURFACE_WINDOW, false);

    int result = -1;
    ImGui::SetCursorScreenPos(ImVec2(pane_mn.x + Cx(24.f), pane_mn.y + Cx(22.f)));
    ImGui::PushID(title);
    if (ImGui::InvisibleButton("##picker-back", ImVec2(Cx(64.f), Cx(64.f))))
    {
        result = -2;
    }
    const float bx = pane_mn.x + Cx(64.f);
    const float by = pane_mn.y + Cx(54.f);
    dl->AddLine(ImVec2(bx + Cx(9.f), by - Cx(9.f)), ImVec2(bx, by), Col::TEXT_HI, Cx(4.f));
    dl->AddLine(ImVec2(bx, by), ImVec2(bx + Cx(9.f), by + Cx(9.f)), Col::TEXT_HI, Cx(4.f));
    TextTracked(dl, FontBody(), Cx(30.f), ImVec2(pane_mn.x + Cx(104.f), pane_mn.y + Cx(38.f)),
            Col::TEXT_HI, title, 0.04f);
    dl->AddLine(ImVec2(pane_mn.x + Cx(24.f), pane_mn.y + Cx(84.f)),
                ImVec2(pane_mx.x - Cx(24.f), pane_mn.y + Cx(84.f)), Col::DIVIDER, Cx(2.f));

    ImGui::SetCursorScreenPos(ImVec2(pane_mn.x + Cx(24.f), pane_mn.y + Cx(100.f)));
    ImGui::BeginChild("##picker-options",
            ImVec2(pane_mx.x - pane_mn.x - Cx(48.f), pane_mx.y - pane_mn.y - Cx(124.f)), false);
    // Clipped child draw list - the option list scrolls.
    dl = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float row_w = pane_mx.x - pane_mn.x - Cx(48.f);
    for (int i = 0; i < count; ++i)
    {
        const ImVec2 r_mn(origin.x, origin.y + Cx(92.f) * i);
        ImGui::SetCursorScreenPos(r_mn);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##opt", ImVec2(row_w, Cx(84.f))))
        {
            result = i;
        }
        ImGui::PopID();
        if (i == current)
        {
            dl->AddRectFilled(r_mn, ImVec2(r_mn.x + row_w, r_mn.y + Cx(84.f)),
                    Col::ACCENT_WASH, Cx(20.f));
        }
        dl->AddText(FontBody(), Cx(30.f), ImVec2(r_mn.x + Cx(28.f), r_mn.y + Cx(27.f)),
                (i == current) ? Col::TEXT_HI : Col::TEXT_MID, options[i]);
        if (i == current)
        {
            const float tx = r_mn.x + row_w - Cx(46.f);
            const float tyc = r_mn.y + Cx(42.f);
            dl->AddLine(ImVec2(tx - Cx(14.f), tyc), ImVec2(tx - Cx(5.f), tyc + Cx(9.f)),
                    Col::ACCENT, Cx(4.f));
            dl->AddLine(ImVec2(tx - Cx(5.f), tyc + Cx(9.f)), ImVec2(tx + Cx(12.f), tyc - Cx(11.f)),
                    Col::ACCENT, Cx(4.f));
        }
    }
    ImGui::Dummy(ImVec2(row_w, Cx(92.f) * count));
    ImGui::EndChild();
    ImGui::PopID();

    return result;
}

} // namespace MobileUi
} // namespace RoR
