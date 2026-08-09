/*
    This source file is part of Trussline, a fork of Rigs of Rods.

    Trussline is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.
*/

#include "GUI_MobileControls.h"

#ifdef __ANDROID__

#include "Actor.h"
#include "AndroidMain.h"
#include "Application.h"
#include "Engine.h"
#include "GameContext.h"
#include "GfxActor.h"
#include "GUIManager.h"
#include "GUI_TopMenubar.h"
#include "InputEngine.h"
#include "MobileUi.h"
#include "OgreImGui.h"
#include "SimBuffers.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

using RoR::GUI::TouchSample; // declared in the header - the steer pad takes a list of them

float Clamp(float value, float minimum, float maximum)
{
    return std::max(minimum, std::min(value, maximum));
}

bool InCircle(const TouchSample& touch, const ImVec2& center, float radius)
{
    const float dx = touch.x - center.x;
    const float dy = touch.y - center.y;
    return dx * dx + dy * dy <= radius * radius;
}

bool InRect(const TouchSample& touch, const ImVec2& minimum, const ImVec2& maximum)
{
    return touch.x >= minimum.x && touch.x <= maximum.x &&
        touch.y >= minimum.y && touch.y <= maximum.y;
}

// One restrained palette for every control: near-black glass when idle, the
// Trussline accent when pressed. Labels render at their own size so a large
// control is not stuck with the 13px UI font.
const ImU32 COL_IDLE_FILL   = IM_COL32(10, 16, 22, 175);
const ImU32 COL_IDLE_RIM    = IM_COL32(165, 190, 210, 150);
const ImU32 COL_ACTIVE_FILL = IM_COL32(26, 138, 204, 225);
const ImU32 COL_ACTIVE_RIM  = IM_COL32(150, 215, 255, 240);
const ImU32 COL_LABEL       = IM_COL32(236, 244, 250, 235);
const ImU32 COL_INNER_GLOW  = IM_COL32(255, 255, 255, 26);

void DrawLabelCentered(ImDrawList* draw, const ImVec2& center, const char* label,
        ImU32 color, float font_size)
{
    ImFont* font = ImGui::GetFont();
    const float base_size = std::max(ImGui::GetFontSize(), 1.0f);
    const ImVec2 base = ImGui::CalcTextSize(label);
    const float k = font_size / base_size;
    draw->AddText(font, font_size,
            ImVec2(center.x - base.x * k * 0.5f, center.y - base.y * k * 0.5f), color, label);
}

// The remaining vehicle classes (aircraft, boat, machinery) share the truck's
// surface treatment through these two wrappers, so the whole overlay stays on
// one visual system even though only frame 1 is laid out to the design grid.
void DrawCircle(ImDrawList* draw, const ImVec2& center, float radius, const char* label, bool active)
{
    RoR::MobileUi::SurfaceCircle(draw, center, radius,
            active ? RoR::MobileUi::Col::ACCENT : RoR::MobileUi::Col::SURFACE_CONTROL, active);
    RoR::MobileUi::TextTrackedCentered(draw, RoR::MobileUi::FontBody(),
            std::max(radius * 0.42f, 15.0f), center, RoR::MobileUi::Col::TEXT_HI, label, 0.04f);
}

void DrawRect(ImDrawList* draw, const ImVec2& minimum, const ImVec2& maximum,
        const char* label, bool active)
{
    const float w = maximum.x - minimum.x;
    const float h = maximum.y - minimum.y;
    RoR::MobileUi::Surface(draw, minimum, maximum, std::min(w, h) * 0.38f,
            active ? RoR::MobileUi::Col::ACCENT : RoR::MobileUi::Col::SURFACE_CONTROL, active);
    RoR::MobileUi::TextTrackedCentered(draw, RoR::MobileUi::FontBody(),
            Clamp(std::min(w, h) * 0.30f, 15.0f, 30.0f),
            ImVec2((minimum.x + maximum.x) * 0.5f, (minimum.y + maximum.y) * 0.5f),
            RoR::MobileUi::Col::TEXT_HI, label, 0.10f);
}

void AddEvent(std::vector<RoR::AndroidMappedInputEvent>& events, int event_id, float value)
{
    value = Clamp(value, 0.0f, 1.0f);
    if (value <= 0.0f)
        return;
    for (size_t i = 0; i < events.size(); ++i)
    {
        if (events[i].event_id == event_id)
        {
            events[i].value = std::max(events[i].value, value);
            return;
        }
    }
    RoR::AndroidMappedInputEvent event;
    event.event_id = event_id;
    event.value = value;
    events.push_back(event);
}

bool AnyTouchInCircle(const std::vector<TouchSample>& touches, const ImVec2& center,
        float radius, bool new_only, TouchSample* match = nullptr)
{
    for (size_t i = 0; i < touches.size(); ++i)
    {
        if ((!new_only || touches[i].is_new) && InCircle(touches[i], center, radius))
        {
            if (match != nullptr)
                *match = touches[i];
            return true;
        }
    }
    return false;
}

bool AnyTouchInRect(const std::vector<TouchSample>& touches, const ImVec2& minimum,
        const ImVec2& maximum, bool new_only, TouchSample* match = nullptr)
{
    for (size_t i = 0; i < touches.size(); ++i)
    {
        if ((!new_only || touches[i].is_new) && InRect(touches[i], minimum, maximum))
        {
            if (match != nullptr)
                *match = touches[i];
            return true;
        }
    }
    return false;
}

int LayoutIndexForActorType(int driveable)
{
    if (driveable == RoR::ActorType::AIRPLANE)
        return 1;
    if (driveable == RoR::ActorType::BOAT)
        return 2;
    if (driveable == RoR::ActorType::MACHINE)
        return 3;
    return 0;
}

/// Diagnostic shrink for the whole touch layer.
///
/// V-165 priced the HUD at 1.28 ms but could not say *why*: a screenful of
/// alpha-blended rounded panels costs both blended fill and draw submission,
/// and the two want opposite fixes (less area and fewer layers vs fewer
/// primitives). Scaling the layer down changes its **area** while leaving the
/// primitive count exactly as it was, so the difference is the fill term.
/// 0.70 linear is 0.49 of the pixels - about half the fill, no other change.
float EffectiveLayoutScale(float configured)
{
    return RoR::App::diag_hud_small_ab->getBool() ? configured * 0.70f : configured;
}

const char* const LAYOUT_NAMES[] = {"Truck", "Aircraft", "Boat", "Machine"};
const char* const LAYOUT_KEYS[] = {"truck", "aircraft", "boat", "machine"};

// Steer pad. The zone is the left half below the top bar: clear of the menubar
// hamburger above (canvas 104,52 96x96) and of the right thumb group (x>=1096).
const float STEER_ZONE_X0 = 0.f;
const float STEER_ZONE_X1 = 800.f;
const float STEER_ZONE_Y0 = 148.f;
const float STEER_ZONE_Y1 = 720.f;

/// Canvas px of finger travel from the touch-down point to full lock, each way.
const float STEER_THROW = 260.f;

/// Canvas px of slack around the touch-down point, so resting a thumb does not
/// creep the wheel.
const float STEER_DEADZONE = 8.f;

/// Self-centring time constant on release. The dial used a per-frame 0.82x with
/// no dt, which is ~1.0 s at the 30 fps default despite claiming 150 ms.
const float STEER_RETURN_TAU = 0.09f;

/// Frame 2's slide-in command sheet. Takes over the whole control layer while
/// open; the driving controls are removed, not dimmed, exactly as designed.
/// Deviation from the mock, recorded: the sim keeps running and the chip reads
/// COMMANDS - the commands are hold-to-actuate physics inputs, so pausing the
/// sim would make every tile inert.
void DrawCommandSheet(ImDrawList* draw, const std::vector<TouchSample>& touches,
        std::vector<RoR::AndroidMappedInputEvent>& events, bool& open)
{
    using namespace RoR;
    using namespace RoR::MobileUi;
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    draw->AddRectFilled(ImVec2(0, 0), display, Col::SCRIM_WORLD);

    // Chip at 120,56  264x72  r20 (shifted right of the camera cutout).
    const ImVec2 chip_mn(Cx(120.f), Cx(56.f));
    const ImVec2 chip_mx(chip_mn.x + Cx(264.f), chip_mn.y + Cx(72.f));
    draw->AddRectFilled(chip_mn, chip_mx, Col::SURFACE_PANEL, Cx(20.f));
    draw->AddRect(chip_mn, chip_mx, IM_COL32(233, 165, 33, 128), Cx(20.f), 0, Cx(2.f));
    TextTrackedCentered(draw, FontBody(), Cx(28.f),
            ImVec2((chip_mn.x + chip_mx.x) * 0.5f, (chip_mn.y + chip_mx.y) * 0.5f),
            Col::WARN, "COMMANDS", 0.10f);

    // Sheet 520,0 to edge, left corners r40 only.
    const ImVec2 sheet_mn(Cx(520.f), 0.f);
    draw->AddRectFilled(sheet_mn, display, Col::SURFACE_WINDOW, Cx(40.f), ImDrawCornerFlags_Left);
    draw->AddLine(ImVec2(sheet_mn.x + Cx(1.f), Cx(40.f)), ImVec2(sheet_mn.x + Cx(1.f), display.y - Cx(40.f)),
            Col::RIM, Cx(2.f));

    TextTracked(draw, FontTitle(), Cx(40.f), ImVec2(Cx(560.f), Cx(56.f)), Col::TEXT_HI, "COMMANDS", 0.04f);
    draw->AddText(FontMicro(), Cx(22.f), ImVec2(Cx(564.f), Cx(110.f)), Col::TEXT_LO,
            "Hold a tile to actuate its command");

    // Close 1424,52  96x96  r28.
    const ImVec2 close_mn(Cx(1424.f), Cx(52.f));
    const ImVec2 close_mx(close_mn.x + Cx(96.f), close_mn.y + Cx(96.f));
    const bool close_tap = AnyTouchInRect(touches, close_mn, close_mx, true);
    Surface(draw, close_mn, close_mx, Cx(28.f),
            close_tap ? Col::ACCENT : Col::SURFACE_CONTROL, close_tap);
    {
        const ImVec2 c((close_mn.x + close_mx.x) * 0.5f, (close_mn.y + close_mx.y) * 0.5f);
        draw->AddLine(ImVec2(c.x - Cx(18.f), c.y - Cx(18.f)), ImVec2(c.x + Cx(18.f), c.y + Cx(18.f)),
                Col::TEXT_HI, Cx(4.f));
        draw->AddLine(ImVec2(c.x - Cx(18.f), c.y + Cx(18.f)), ImVec2(c.x + Cx(18.f), c.y - Cx(18.f)),
                Col::TEXT_HI, Cx(4.f));
    }
    if (close_tap)
        open = false;

    // Command grid: origin 560,164; 4 x 3 tiles 220x112 r24, gap 16.
    for (int i = 0; i < 12; ++i)
    {
        const int col = i % 4, row = i / 4;
        const ImVec2 mn(Cx(560.f + col * 236.f), Cx(164.f + row * 128.f));
        const ImVec2 mx(mn.x + Cx(220.f), mn.y + Cx(112.f));
        const bool held = AnyTouchInRect(touches, mn, mx, false);
        AddEvent(events, EV_COMMANDS_01 + i, held ? 1.0f : 0.0f);
        Surface(draw, mn, mx, Cx(24.f), held ? Col::ACCENT : Col::SURFACE_CONTROL, held);
        char id[8];
        std::snprintf(id, sizeof(id), "C%d", i + 1);
        TextTrackedCentered(draw, FontTitle(), Cx(44.f),
                ImVec2((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f - Cx(10.f)), Col::TEXT_HI, id, 0.0f);
        TextTrackedCentered(draw, FontMicro(), Cx(18.f),
                ImVec2((mn.x + mx.x) * 0.5f, mx.y - Cx(22.f)),
                held ? Col::TEXT_HI : Col::TEXT_LO, held ? "ACTIVE" : "HOLD", 0.14f);
    }

    // Action row: origin 560,556; 7 tiles 124x128 r24, gap 12. PAUSE opens the
    // pause menu and is the only warn-tinted tile.
    struct SheetAction { const char* label; int event_id; bool hold; bool warn; };
    const SheetAction actions[7] = {
        {"REPAIR", EV_COMMON_REPAIR_TRUCK,       false, false},
        {"RESET",  EV_COMMON_RESET_TRUCK,        false, false},
        {"LIGHTS", EV_COMMON_CYCLE_TRUCK_LIGHTS, false, false},
        {"HORN",   EV_TRUCK_HORN,                true,  false},
        {"CAMERA", EV_CAMERA_CYCLE_VEHICLE,      false, false},
        {"MAP",    EV_SURVEY_MAP_CYCLE,          false, false},
        {"PAUSE",  EV_COMMON_QUIT_GAME,          false, true},
    };
    for (int i = 0; i < 7; ++i)
    {
        const ImVec2 mn(Cx(560.f + i * 136.f), Cx(556.f));
        const ImVec2 mx(mn.x + Cx(124.f), mn.y + Cx(128.f));
        const bool active = actions[i].hold
                ? AnyTouchInRect(touches, mn, mx, false)
                : AnyTouchInRect(touches, mn, mx, true);
        if (active)
            AddEvent(events, actions[i].event_id, 1.0f);
        if (actions[i].warn)
        {
            draw->AddRectFilled(mn, mx, IM_COL32(233, 165, 33, 36), Cx(24.f));
            draw->AddRect(mn, mx, IM_COL32(233, 165, 33, 140), Cx(24.f), 0, Cx(2.f));
        }
        else
        {
            Surface(draw, mn, mx, Cx(24.f), active ? Col::ACCENT : Col::SURFACE_CONTROL, active);
        }
        const ImVec2 icon_c((mn.x + mx.x) * 0.5f, mn.y + Cx(46.f));
        const ImU32 icon_col = actions[i].warn ? Col::WARN : Col::TEXT_HI;
        switch (i) // simple geometric icons, per the design's own allowance
        {
        case 0: // repair: ring + handle
            draw->AddCircle(icon_c, Cx(14.f), icon_col, 24, Cx(4.f));
            draw->AddLine(ImVec2(icon_c.x + Cx(9.f), icon_c.y + Cx(9.f)),
                    ImVec2(icon_c.x + Cx(20.f), icon_c.y + Cx(20.f)), icon_col, Cx(5.f));
            break;
        case 1: // reset: circular arrow
            draw->PathClear();
            draw->PathArcTo(icon_c, Cx(14.f), 0.6f, 5.6f, 20);
            draw->PathStroke(icon_col, 0, Cx(4.f));
            draw->AddTriangleFilled(ImVec2(icon_c.x + Cx(18.f), icon_c.y - Cx(4.f)),
                    ImVec2(icon_c.x + Cx(8.f), icon_c.y - Cx(10.f)),
                    ImVec2(icon_c.x + Cx(10.f), icon_c.y + Cx(4.f)), icon_col);
            break;
        case 2: // lights: sun
            draw->AddCircleFilled(icon_c, Cx(8.f), icon_col, 20);
            for (int r = 0; r < 8; ++r)
            {
                const float a = r * 0.7853981f;
                draw->AddLine(ImVec2(icon_c.x + std::cos(a) * Cx(13.f), icon_c.y + std::sin(a) * Cx(13.f)),
                        ImVec2(icon_c.x + std::cos(a) * Cx(19.f), icon_c.y + std::sin(a) * Cx(19.f)),
                        icon_col, Cx(3.f));
            }
            break;
        case 3: // horn: dot + arcs
            draw->AddCircleFilled(ImVec2(icon_c.x - Cx(6.f), icon_c.y), Cx(6.f), icon_col, 16);
            draw->PathClear();
            draw->PathArcTo(ImVec2(icon_c.x - Cx(6.f), icon_c.y), Cx(13.f), -0.9f, 0.9f, 12);
            draw->PathStroke(icon_col, 0, Cx(3.f));
            draw->PathClear();
            draw->PathArcTo(ImVec2(icon_c.x - Cx(6.f), icon_c.y), Cx(20.f), -0.9f, 0.9f, 12);
            draw->PathStroke(icon_col, 0, Cx(3.f));
            break;
        case 4: // camera: body + lens
            draw->AddRect(ImVec2(icon_c.x - Cx(16.f), icon_c.y - Cx(10.f)),
                    ImVec2(icon_c.x + Cx(16.f), icon_c.y + Cx(12.f)), icon_col, Cx(4.f), 0, Cx(3.f));
            draw->AddCircle(icon_c, Cx(6.f), icon_col, 16, Cx(3.f));
            break;
        case 5: // map: diamond
        {
            const ImVec2 pts[4] = {
                ImVec2(icon_c.x, icon_c.y - Cx(14.f)), ImVec2(icon_c.x + Cx(14.f), icon_c.y),
                ImVec2(icon_c.x, icon_c.y + Cx(14.f)), ImVec2(icon_c.x - Cx(14.f), icon_c.y)};
            draw->AddPolyline(pts, 4, icon_col, true, Cx(3.f));
            break;
        }
        case 6: // pause: two bars
            draw->AddRectFilled(ImVec2(icon_c.x - Cx(10.f), icon_c.y - Cx(13.f)),
                    ImVec2(icon_c.x - Cx(3.f), icon_c.y + Cx(13.f)), icon_col, Cx(2.f));
            draw->AddRectFilled(ImVec2(icon_c.x + Cx(3.f), icon_c.y - Cx(13.f)),
                    ImVec2(icon_c.x + Cx(10.f), icon_c.y + Cx(13.f)), icon_col, Cx(2.f));
            break;
        }
        TextTrackedCentered(draw, FontMicro(), Cx(17.f),
                ImVec2((mn.x + mx.x) * 0.5f, mx.y - Cx(26.f)), icon_col, actions[i].label, 0.14f);
    }
}

} // namespace

#endif // __ANDROID__

namespace RoR {
namespace GUI {

void MobileControls::RestoreDefaults()
{
    m_auto_accelerate = false;
    m_machinery_sliders = false;
    for (int i = 0; i < 4; ++i)
        RestoreLayoutDefaults(i);
}

void MobileControls::RestoreLayoutDefaults(int layout_index)
{
    if (layout_index < 0 || layout_index >= 4)
        return;
    LayoutPreset& layout = m_layouts[layout_index];
    // Anchors are the design's frame-1 group centres expressed as fractions of
    // the 1600x720 canvas: steering dial (208, 532), right-hand group (1318, 478).
    layout.scale = 1.0f;
    layout.wheel_x = 0.130f;
    layout.wheel_y = 0.739f;
    layout.pedals_x = 0.824f;
    layout.pedals_y = 0.664f;
}

void MobileControls::EnsureLoaded()
{
    if (!m_loaded)
    {
        m_loaded = true;
        Load();
    }
}

void MobileControls::Load()
{
#ifdef __ANDROID__
    RestoreDefaults();
    const char* data_path = AndroidGetInternalDataPath();
    if (data_path == nullptr)
        return;
    const std::string path = std::string(data_path) + "/mobile-controls.cfg";
    FILE* file = std::fopen(path.c_str(), "rb");
    if (file == nullptr)
        return;
    char key[48];
    float value = 0.0f;
    int file_version = 1;
    while (std::fscanf(file, "%47[^=]=%f\n", key, &value) == 2)
    {
        const std::string name(key);
        if (name == "layout_version") file_version = static_cast<int>(value);
        // "steering" selected the dial or tilt steering, both retired for the
        // touch-anywhere pad. Older files still carry it; ignore it silently
        // rather than letting the scan fall through to a warning.
        else if (name == "steering") { /* obsolete */ }
        else if (name == "auto_accelerate") m_auto_accelerate = value != 0.0f;
        else if (name == "machinery_sliders") m_machinery_sliders = value != 0.0f;
        // Unqualified keys migrate the original one-layout format to truck.
        else if (name == "scale") m_layouts[0].scale = Clamp(value, 0.70f, 1.40f);
        else if (name == "wheel_x") m_layouts[0].wheel_x = Clamp(value, 0.05f, 0.95f);
        else if (name == "wheel_y") m_layouts[0].wheel_y = Clamp(value, 0.10f, 0.95f);
        else if (name == "pedals_x") m_layouts[0].pedals_x = Clamp(value, 0.05f, 0.95f);
        else if (name == "pedals_y") m_layouts[0].pedals_y = Clamp(value, 0.10f, 0.95f);
        else
        {
            for (int i = 0; i < 4; ++i)
            {
                const std::string prefix = std::string(LAYOUT_KEYS[i]) + "_";
                if (name == prefix + "scale") m_layouts[i].scale = Clamp(value, 0.70f, 1.40f);
                else if (name == prefix + "wheel_x") m_layouts[i].wheel_x = Clamp(value, 0.05f, 0.95f);
                else if (name == prefix + "wheel_y") m_layouts[i].wheel_y = Clamp(value, 0.10f, 0.95f);
                else if (name == prefix + "pedals_x") m_layouts[i].pedals_x = Clamp(value, 0.05f, 0.95f);
                else if (name == prefix + "pedals_y") m_layouts[i].pedals_y = Clamp(value, 0.10f, 0.95f);
            }
        }
    }
    std::fclose(file);

    // Files from before the layout rebalance carry positions/scales tuned for
    // the old, smaller controls (and the off-screen shift group). Keep the
    // user's preference toggles, retire their stale geometry once.
    if (file_version < 3)
    {
        for (int i = 0; i < 4; ++i)
            RestoreLayoutDefaults(i);
        Save();
    }
#endif
}

void MobileControls::Save()
{
#ifdef __ANDROID__
    const char* data_path = AndroidGetInternalDataPath();
    if (data_path == nullptr)
        return;
    const std::string path = std::string(data_path) + "/mobile-controls.cfg";
    FILE* file = std::fopen(path.c_str(), "wb");
    if (file == nullptr)
        return;
    std::fprintf(file, "layout_version=4\n");
    std::fprintf(file, "auto_accelerate=%d\nmachinery_sliders=%d\n",
            m_auto_accelerate ? 1 : 0, m_machinery_sliders ? 1 : 0);
    for (int i = 0; i < 4; ++i)
    {
        const LayoutPreset& layout = m_layouts[i];
        std::fprintf(file, "%s_scale=%.4f\n%s_wheel_x=%.4f\n%s_wheel_y=%.4f\n",
                LAYOUT_KEYS[i], layout.scale, LAYOUT_KEYS[i], layout.wheel_x,
                LAYOUT_KEYS[i], layout.wheel_y);
        std::fprintf(file, "%s_pedals_x=%.4f\n%s_pedals_y=%.4f\n",
                LAYOUT_KEYS[i], layout.pedals_x, LAYOUT_KEYS[i], layout.pedals_y);
    }
    std::fclose(file);
#endif
}

void MobileControls::ResetInput()
{
#ifdef __ANDROID__
    AndroidSetTouchInputEvents(nullptr, 0);
    AndroidSetTouchOverlayCapturing(false);
#endif
    m_previous_touch_ids.clear();
    m_layout_drag_pointer = -1;
    m_layout_drag_target = 0;
    // Drop steering hard rather than letting it decay while the controls are
    // gone; re-arm the discovery hint for the next time driving resumes.
    m_steer_pointer = -1;
    m_steer_value = 0.0f;
    m_steer_alpha = 0.0f;
    m_steer_hint_timer = 5.0f;
}

void MobileControls::DrawSettings()
{
#ifdef __ANDROID__
    EnsureLoaded();
    ImGui::Separator();
    ImGui::TextUnformatted("Touch controls");
    ImGui::Text("Editing %s layout", LAYOUT_NAMES[m_active_layout]);
    ImGui::TextDisabled("Steer by touching anywhere on the left of the screen.");
    if (ImGui::Checkbox("Auto-accelerate", &m_auto_accelerate))
        Save();
    if (ImGui::Checkbox("Machinery sliders (instead of twin sticks)", &m_machinery_sliders))
        Save();
    LayoutPreset& active_layout = m_layouts[m_active_layout];
    if (ImGui::SliderFloat("Control scale", &active_layout.scale, 0.70f, 1.40f, "%.2fx"))
        Save();
    if (ImGui::Button(m_edit_layout ? "Finish moving controls" : "Move controls on next drive"))
    {
        m_edit_layout = !m_edit_layout;
        Save();
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset current layout"))
    {
        RestoreLayoutDefaults(m_active_layout);
        Save();
    }

#endif
}

void MobileControls::DrawSettingsCards(MobileUi::CardColumns& cols, ImDrawList* dl)
{
#ifdef __ANDROID__
    using namespace MobileUi;
    EnsureLoaded();

    {
        Card card = ColumnsNext(cols, dl, "STEERING");
        RowNote(card, "Steer by touching anywhere on the left half of the screen. "
                "The slider appears under your thumb, so there is nothing to find.");
        if (RowToggle(card, "autoacc", "Auto-accelerate",
                "Holds a light throttle so you can steer with one hand", &m_auto_accelerate))
        {
            Save();
        }
        ColumnsCommit(cols, card);
    }

    {
        Card card = ColumnsNext(cols, dl, "LAYOUT");
        RowValue(card, "Editing layout", LAYOUT_NAMES[m_active_layout]);
        LayoutPreset& active_layout = m_layouts[m_active_layout];
        if (RowSliderFloat(card, "ctlscale", "Control scale", nullptr,
                &active_layout.scale, 0.70f, 1.40f, "%.2fx"))
        {
            Save();
        }
        if (RowToggle(card, "editlayout", "Move controls on next drive",
                "Drag the pedal group to reposition it", &m_edit_layout))
        {
            Save();
        }
        if (RowAction(card, "resetlayout", "Reset this layout", nullptr, nullptr, true))
        {
            RestoreLayoutDefaults(m_active_layout);
            Save();
        }
        if (RowToggle(card, "machsliders", "Machinery sliders",
                "Instead of twin sticks, for cranes and diggers", &m_machinery_sliders))
        {
            Save();
        }
        ColumnsCommit(cols, card);
    }

#else
    (void)cols; (void)dl;
#endif
}

float MobileControls::UpdateSteerPad(ImDrawList* draw, const std::vector<TouchSample>& touches,
        const std::set<int>& current_ids)
{
#ifdef __ANDROID__
    using namespace MobileUi;
    const float dt = std::max(ImGui::GetIO().DeltaTime, 1.0e-4f);
    const ImVec2 zone_mn(Cx(STEER_ZONE_X0), Cx(STEER_ZONE_Y0));
    const ImVec2 zone_mx(Cx(STEER_ZONE_X1), Cx(STEER_ZONE_Y1));
    const float throw_px = Cx(STEER_THROW);

    // Release first: a captured finger is gone when its id leaves the *physical*
    // id set. `touches` cannot answer this - it empties whenever Dear ImGui
    // claims the pointer - so a held gesture would otherwise drop every time a
    // second finger brushed a panel.
    if (m_steer_pointer >= 0 && current_ids.count(m_steer_pointer) == 0)
    {
        m_steer_pointer = -1;
    }

    // Capture: the first genuinely new finger to land in the zone owns steering
    // until it lifts. The synthetic id -1000 is excluded - it is re-reported as
    // new every frame it exists, so it would re-arm the pad continuously.
    if (m_steer_pointer < 0)
    {
        for (size_t i = 0; i < touches.size(); ++i)
        {
            if (!touches[i].is_new || touches[i].id == -1000)
                continue;
            if (!InRect(touches[i], zone_mn, zone_mx))
                continue;
            m_steer_pointer = touches[i].id;
            m_steer_origin_x = touches[i].x;
            m_steer_origin_y = touches[i].y;
            m_steer_hint_timer = 0.0f; // discovered; stop advertising
            break;
        }
    }

    bool held = false;
    if (m_steer_pointer >= 0)
    {
        for (size_t i = 0; i < touches.size(); ++i)
        {
            if (touches[i].id != m_steer_pointer)
                continue;
            held = true;
            // Travel from the touch-down point, not absolute position: the whole
            // point is that the wheel is wherever your thumb already is. Past
            // full lock it clamps rather than re-centring, so lock is a fixed
            // distance you can find without looking.
            const float dx = touches[i].x - m_steer_origin_x;
            const float slack = Cx(STEER_DEADZONE);
            const float travel = (std::fabs(dx) <= slack)
                    ? 0.0f : (dx > 0.0f ? dx - slack : dx + slack);
            m_steer_value = Clamp(travel / throw_px, -1.0f, 1.0f);
            break;
        }
    }

    if (!held)
    {
        m_steer_value *= std::exp(-dt / STEER_RETURN_TAU);
        if (std::fabs(m_steer_value) < 0.004f)
            m_steer_value = 0.0f;
    }

    // Fade the widget in fast and out slowly, so a quick correction does not
    // strobe and a released pad does not vanish before the wheel has centred.
    const float target_alpha = held ? 1.0f : 0.0f;
    const float fade_tau = held ? 0.04f : 0.11f;
    m_steer_alpha += (target_alpha - m_steer_alpha) * std::min(1.0f, dt / fade_tau);

    if (m_steer_alpha > 0.01f)
    {
        // Keep the drawn track inside the zone even when the finger lands near
        // an edge; the *mapping* stays relative to the untouched origin, so
        // clamping the visuals never moves the steering centre.
        const float half_w = throw_px + Cx(56.f);
        const float cx = Clamp(m_steer_origin_x, zone_mn.x + half_w, zone_mx.x - half_w);
        const float cy = Clamp(m_steer_origin_y, zone_mn.y + Cx(56.f), zone_mx.y - Cx(56.f));
        const float a = m_steer_alpha;
        auto fade = [a](ImU32 col, float mul) {
            const float base = static_cast<float>((col >> IM_COL32_A_SHIFT) & 0xFF);
            const ImU32 alpha = static_cast<ImU32>(Clamp(base * mul * a, 0.f, 255.f));
            return (col & ~IM_COL32_A_MASK) | (alpha << IM_COL32_A_SHIFT);
        };

        const ImVec2 track_mn(cx - half_w, cy - Cx(48.f));
        const ImVec2 track_mx(cx + half_w, cy + Cx(48.f));
        draw->AddRectFilled(track_mn, track_mx, fade(Col::SURFACE_CONTROL, 0.38f), Cx(48.f));
        draw->AddRect(track_mn, track_mx, fade(Col::RIM, 1.3f), Cx(48.f), 0, Cx(2.f));

        const float thumb_x = cx + m_steer_value * throw_px;
        draw->AddRectFilled(ImVec2(std::min(cx, thumb_x), cy - Cx(5.f)),
                ImVec2(std::max(cx, thumb_x), cy + Cx(5.f)), fade(Col::ACCENT, 0.45f), Cx(5.f));
        draw->AddLine(ImVec2(cx, cy - Cx(22.f)), ImVec2(cx, cy + Cx(22.f)),
                fade(Col::RIM, 1.6f), Cx(2.f));

        draw->AddCircleFilled(ImVec2(thumb_x, cy), Cx(44.f), fade(Col::ACCENT, 0.90f), 32);
        draw->AddCircle(ImVec2(thumb_x, cy), Cx(44.f), fade(Col::ACCENT_RIM, 1.0f), 32, Cx(3.f));
    }
    else if (m_steer_hint_timer > 0.0f)
    {
        // The pad is invisible until touched, so it needs advertising once.
        m_steer_hint_timer -= dt;
        const float a = Clamp(m_steer_hint_timer, 0.0f, 1.0f);
        const ImU32 col = (Col::TEXT_LO & ~IM_COL32_A_MASK)
                | (static_cast<ImU32>(a * 255.f) << IM_COL32_A_SHIFT);
        TextTracked(draw, FontMicro(), Cx(20.f),
                ImVec2(Cx(120.f), zone_mx.y - Cx(72.f)), col,
                "TOUCH ANYWHERE HERE TO STEER", 0.16f);
    }

    return m_steer_value;
#else
    (void)draw; (void)touches; (void)current_ids;
    return 0.0f;
#endif
}

void MobileControls::DrawGearSpeedPill(ImDrawList* draw, GfxActor* player_gfx_actor)
{
#ifdef __ANDROID__
    if (draw == nullptr || player_gfx_actor == nullptr)
        return;

    // 316x132 r32, in the top-right corner beside the CMDS toggle (owner
    // request; the design put it at 704,544, mid-screen bottom). Its right edge
    // sits 16 canvas px left of CMDS and its bottom lines up with CMDS at y148,
    // which also leaves 16px of air above the camera row at y164. Anchored from
    // the display's right edge, not from canvas x, so the corner cluster stays
    // in the corner on aspects other than 2.222:1.
    const auto& sb = player_gfx_actor->GetSimDataBuffer();
    const ImVec2 mn(MobileUi::CxR(512.f), MobileUi::Cx(16.f));
    const ImVec2 mx(mn.x + MobileUi::Cx(316.f), mn.y + MobileUi::Cx(132.f));
    MobileUi::Surface(draw, mn, mx, MobileUi::Cx(32.f), MobileUi::Col::SURFACE_PANEL, false);

    // GEAR block: micro caps over a 70px glyph, N for neutral, R for reverse.
    MobileUi::TextTrackedCentered(draw, MobileUi::FontMicro(), MobileUi::Cx(20.f),
            ImVec2(mn.x + MobileUi::Cx(76.f), mn.y + MobileUi::Cx(26.f)),
            MobileUi::Col::TEXT_LO, "GEAR", 0.16f);
    char gear_text[8];
    const int gear = sb.simbuf_gear;
    if (gear == 0)       std::snprintf(gear_text, sizeof(gear_text), "N");
    else if (gear < 0)   std::snprintf(gear_text, sizeof(gear_text), "R");
    else                 std::snprintf(gear_text, sizeof(gear_text), "%d", gear);
    MobileUi::TextTrackedCentered(draw, MobileUi::FontGear(), MobileUi::Cx(70.f),
            ImVec2(mn.x + MobileUi::Cx(76.f), mn.y + MobileUi::Cx(71.f)),
            MobileUi::Col::TEXT_HI, gear_text, 0.0f);

    draw->AddLine(ImVec2(mn.x + MobileUi::Cx(144.f), mn.y + MobileUi::Cx(26.f)),
            ImVec2(mn.x + MobileUi::Cx(144.f), mn.y + MobileUi::Cx(98.f)),
            MobileUi::Col::RIM, MobileUi::Cx(2.f));

    // Speed, right-aligned with the unit on the same baseline.
    const float speed_kph = std::fabs(sb.simbuf_node0_velo.length()) * 3.6f;
    char speed_text[8];
    std::snprintf(speed_text, sizeof(speed_text), "%d", static_cast<int>(speed_kph + 0.5f));
    // The unit sits at the micro face's own 20px - it was drawn at 22, which is
    // a 1.11x rescale of the atlas and reads soft next to the 1:1 speed digits.
    const float unit_w = MobileUi::TextTrackedWidth(MobileUi::FontMicro(), MobileUi::Cx(20.f), "km/h", 0.10f);
    const float speed_w = MobileUi::TextTrackedWidth(MobileUi::FontNumeral(), MobileUi::Cx(88.f), speed_text, -0.02f);
    const float right = mx.x - MobileUi::Cx(22.f);
    MobileUi::TextTracked(draw, MobileUi::FontMicro(), MobileUi::Cx(20.f),
            ImVec2(right - unit_w, mn.y + MobileUi::Cx(76.f)),
            MobileUi::Col::TEXT_MID, "km/h", 0.10f);
    MobileUi::TextTracked(draw, MobileUi::FontNumeral(), MobileUi::Cx(88.f),
            ImVec2(right - unit_w - MobileUi::Cx(8.f) - speed_w, mn.y + MobileUi::Cx(14.f)),
            MobileUi::Col::TEXT_HI, speed_text, -0.02f);

    // RPM bar, turning danger past 86% of max.
    const ImVec2 bar_mn(mn.x + MobileUi::Cx(20.f), mx.y - MobileUi::Cx(26.f));
    const ImVec2 bar_mx(mx.x - MobileUi::Cx(20.f), bar_mn.y + MobileUi::Cx(10.f));
    draw->AddRectFilled(bar_mn, bar_mx, MobileUi::Col::TRACK, MobileUi::Cx(5.f));
    if (sb.simbuf_has_engine && sb.simbuf_engine_max_rpm > 0.f)
    {
        // RPM: fills with revs, drops on an upshift, and past the static red
        // zone the limiter holds it - the cue to gear up.
        const float ratio = Clamp(sb.simbuf_engine_rpm / sb.simbuf_engine_max_rpm, 0.f, 1.f);
        if (ratio > 0.01f)
        {
            draw->AddRectFilled(bar_mn,
                    ImVec2(bar_mn.x + (bar_mx.x - bar_mn.x) * ratio, bar_mx.y),
                    ratio > 0.86f ? MobileUi::Col::DANGER : MobileUi::Col::ACCENT,
                    MobileUi::Cx(5.f));
        }
        draw->AddRectFilled(ImVec2(bar_mn.x + (bar_mx.x - bar_mn.x) * 0.86f, bar_mn.y),
                bar_mx, IM_COL32(224, 82, 74, 60), MobileUi::Cx(5.f),
                ImDrawCornerFlags_Right);
    }
#else
    (void)draw; (void)player_gfx_actor;
#endif
}

void MobileControls::Draw(GfxActor* player_gfx_actor, bool blocked)
{
#ifdef __ANDROID__
    EnsureLoaded();
    if (blocked)
    {
        ResetInput();
        return;
    }
    // These controls draw into the foreground draw list, so Dear ImGui's own
    // hover test cannot see them. Capturing unconditionally therefore swallowed
    // `io.MouseDown` for *every* in-sim ImGui surface - the top menubar, T-panel,
    // survey map and console were all unclickable while a vehicle was active
    // (found in Phase 5.5; the menubar had been invisible before, which hid it).
    // Yield the pointer whenever Dear ImGui reports it is over one of its windows.
    // Caveat: `WantCaptureMouse` follows the primary pointer only, so holding a
    // second finger on a pedal while the primary rests on a panel yields both.
    const bool imgui_wants_touch = ImGui::GetIO().WantCaptureMouse;
    AndroidSetTouchOverlayCapturing(!imgui_wants_touch);

    AndroidTouchState state;
    AndroidGetTouchState(state);
    std::vector<TouchSample> touches;
    std::set<int> current_ids;
    for (int i = 0; i < state.count; ++i)
    {
        // `current_ids` tracks which fingers are physically down and is filled
        // unconditionally; `touches` is the interaction list and yields to Dear
        // ImGui. Gating both on `imgui_wants_touch` made a held finger look
        // released the instant any other finger touched a panel - every
        // capture-based gesture (steering, layout drag) then dropped mid-stroke,
        // and every still-held finger re-reported `is_new` the frame after.
        current_ids.insert(state.points[i].id);
        if (imgui_wants_touch)
            continue;

        TouchSample sample;
        sample.id = state.points[i].id;
        sample.x = state.points[i].x;
        sample.y = state.points[i].y;
        sample.is_new = m_previous_touch_ids.count(sample.id) == 0;
        touches.push_back(sample);
    }
    // A shell-injected or very quick physical tap may enter and leave within
    // one GameActivity buffer swap. Preserve its edge for toggle buttons.
    if (touches.empty() && !imgui_wants_touch && state.primary_pressed && state.has_position)
    {
        TouchSample tap = {-1000, state.primary_x, state.primary_y, true};
        touches.push_back(tap);
    }

    ImGuiIO& io = ImGui::GetIO();
    const float width = io.DisplaySize.x;
    const float height = io.DisplaySize.y;
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    std::vector<AndroidMappedInputEvent> events;

    if (player_gfx_actor == nullptr)
    {
        const ImVec2 minimum(width * 0.40f, height - 92.0f);
        const ImVec2 maximum(width * 0.60f, height - 24.0f);
        const bool pressed = AnyTouchInRect(touches, minimum, maximum, true);
        if (pressed)
            AddEvent(events, EV_COMMON_GET_NEW_VEHICLE, 1.0f);
        DrawRect(draw, minimum, maximum, "SPAWN VEHICLE", pressed);
        AndroidSetTouchInputEvents(events.empty() ? nullptr : &events[0], static_cast<int>(events.size()));
        m_previous_touch_ids = current_ids;
        return;
    }

    const int driveable = player_gfx_actor->GetSimDataBuffer().simbuf_driveable;
    m_active_layout = LayoutIndexForActorType(driveable);
    LayoutPreset& layout = m_layouts[m_active_layout];
    const float scale = EffectiveLayoutScale(layout.scale);
    const float radius = 82.0f * scale;
    ImVec2 wheel(width * layout.wheel_x, height * layout.wheel_y);
    ImVec2 pedals(width * layout.pedals_x, height * layout.pedals_y);
    if (m_drawer_open)
    {
        // The sheet owns the whole control layer while open (design frame 2);
        // its close button is drawn where the toggle normally sits.
        DrawCommandSheet(draw, touches, events, m_drawer_open);
        AndroidSetTouchInputEvents(events.empty() ? nullptr : &events[0], static_cast<int>(events.size()));
        m_previous_touch_ids = current_ids;
        return;
    }

    // Drawer toggle - design frame 1: 1420,52  96x96  r28, clear of Android's
    // right-side gesture inset. Anchored from the display's right edge so it
    // holds the corner on aspects other than the canvas' own 2.222:1.
    const ImVec2 drawer_min(MobileUi::CxR(180.f), MobileUi::Cx(52.f));
    const ImVec2 drawer_max(drawer_min.x + MobileUi::Cx(96.f), drawer_min.y + MobileUi::Cx(96.f));
    if (AnyTouchInRect(touches, drawer_min, drawer_max, true))
    {
        m_drawer_open = !m_drawer_open;
        if (m_drawer_open)
        {
            // The sheet's scrim only dims windows; a dimmed legacy panel under
            // the COMMANDS chip reads as clutter.
            App::GetGuiManager()->TopMenubar.CloseLegacyMenu();
        }
    }
    MobileUi::Surface(draw, drawer_min, drawer_max, MobileUi::Cx(28.f),
            m_drawer_open ? MobileUi::Col::ACCENT : MobileUi::Col::SURFACE_CONTROL, m_drawer_open);
    {
        // 3x3 dot grid with the bottom row in the accent, over a caps label.
        const float d = MobileUi::Cx(10.f), gap = MobileUi::Cx(5.f);
        const float grid_w = d * 3.f + gap * 2.f;
        const float ox = (drawer_min.x + drawer_max.x) * 0.5f - grid_w * 0.5f;
        const float oy = drawer_min.y + MobileUi::Cx(20.f);
        for (int row = 0; row < 3; ++row)
        {
            for (int col = 0; col < 3; ++col)
            {
                const ImVec2 p(ox + col * (d + gap), oy + row * (d + gap));
                draw->AddRectFilled(p, ImVec2(p.x + d, p.y + d),
                        (row == 2 && !m_drawer_open) ? MobileUi::Col::ACCENT : MobileUi::Col::TEXT_HI,
                        MobileUi::Cx(2.f));
            }
        }
        MobileUi::TextTrackedCentered(draw, MobileUi::FontMicro(), MobileUi::Cx(15.f),
                ImVec2((drawer_min.x + drawer_max.x) * 0.5f, drawer_max.y - MobileUi::Cx(18.f)),
                MobileUi::Col::TEXT_MID, m_drawer_open ? "CLOSE" : "CMDS", 0.12f);
    }

    if (m_edit_layout)
    {
        TouchSample sample;
        // A truck has no left-hand widget to place any more - steering is a pad
        // that appears wherever the thumb lands - so only the vehicle classes
        // that still anchor a stick to `wheel` offer that handle.
        const bool wheel_is_placeable = (driveable != ActorType::TRUCK);
        if (m_layout_drag_pointer < 0)
        {
            if (wheel_is_placeable && AnyTouchInCircle(touches, wheel, radius * 1.25f, true, &sample))
            {
                m_layout_drag_target = 1;
                m_layout_drag_pointer = sample.id;
            }
            else if (AnyTouchInCircle(touches, pedals, radius * 1.45f, true, &sample))
            {
                m_layout_drag_target = 2;
                m_layout_drag_pointer = sample.id;
            }
        }
        for (size_t i = 0; i < touches.size(); ++i)
        {
            if (touches[i].id != m_layout_drag_pointer)
                continue;
            if (m_layout_drag_target == 1)
            {
                layout.wheel_x = Clamp(touches[i].x / width, 0.05f, 0.95f);
                layout.wheel_y = Clamp(touches[i].y / height, 0.10f, 0.92f);
            }
            else if (m_layout_drag_target == 2)
            {
                layout.pedals_x = Clamp(touches[i].x / width, 0.05f, 0.95f);
                layout.pedals_y = Clamp(touches[i].y / height, 0.10f, 0.92f);
            }
        }
        if (m_layout_drag_pointer >= 0 && current_ids.count(m_layout_drag_pointer) == 0)
        {
            m_layout_drag_pointer = -1;
            m_layout_drag_target = 0;
            Save();
        }
        draw->AddText(ImVec2(width * 0.38f, 20.0f), IM_COL32(255, 220, 80, 255),
                "LAYOUT EDIT: drag the steering and pedal groups; finish in Controls");
    }

    if (driveable == ActorType::TRUCK)
    {
        // Frame 1 of docs/design/ui-design-tokens.md, transcribed. Canvas values
        // are the document's own; `U()` maps them onto this display and folds in
        // the user's control-scale preference.
        const float S = MobileUi::CanvasScale() * EffectiveLayoutScale(layout.scale);
        auto U = [S](float canvas) { return canvas * S; };

        // --- Steering: touch anywhere on the left ---------------------------
        const float steering = this->UpdateSteerPad(draw, touches, current_ids);
        AddEvent(events, EV_TRUCK_STEER_LEFT, std::max(-steering, 0.0f));
        AddEvent(events, EV_TRUCK_STEER_RIGHT, std::max(steering, 0.0f));

        // --- Right thumb group ---------------------------------------------
        // `pedals` is the group's centre; the document's offsets are relative to
        // its top-left, so shift by half the 444x412 box.
        const ImVec2 grp(pedals.x - U(222.f), pedals.y - U(206.f));
        auto at = [&](float ox, float oy) { return ImVec2(grp.x + U(ox), grp.y + U(oy)); };

        const float btn_r = U(48.f); // 96x96 round buttons
        const ImVec2 c_gdn = at(152.f + 48.f, 48.f);
        const ImVec2 c_gup = at(304.f + 48.f, 48.f);
        const ImVec2 c_mode = at(48.f, 180.f + 48.f);
        const ImVec2 c_clutch = at(48.f, 316.f + 48.f);

        if (AnyTouchInCircle(touches, c_gdn, btn_r, true)) AddEvent(events, EV_TRUCK_SHIFT_DOWN, 1.0f);
        if (AnyTouchInCircle(touches, c_gup, btn_r, true)) AddEvent(events, EV_TRUCK_SHIFT_UP, 1.0f);

        // Gearbox mode cycles AUTO (self-shifting) -> SEMI (G-/G+ shifts, auto
        // clutch) -> MAN (shifts plus the CL clutch). This drives the real
        // engine mode; it is NOT an auto-throttle (owner feedback - the old
        // button held 62% throttle and read as "auto just moves you").
        EnginePtr engine = player_gfx_actor->GetActor() != nullptr
                ? player_gfx_actor->GetActor()->ar_engine : EnginePtr();
        SimGearboxMode gearbox_mode = engine != nullptr ? engine->getAutoMode() : SimGearboxMode::AUTO;
        if (engine != nullptr && AnyTouchInCircle(touches, c_mode, btn_r, true))
        {
            gearbox_mode = (gearbox_mode == SimGearboxMode::AUTO)      ? SimGearboxMode::SEMI_AUTO
                         : (gearbox_mode == SimGearboxMode::SEMI_AUTO) ? SimGearboxMode::MANUAL
                                                                       : SimGearboxMode::AUTO;
            engine->setAutoMode(gearbox_mode);
            App::sim_gearbox_mode->setVal(static_cast<int>(gearbox_mode));
        }
        const bool clutch_enabled = (gearbox_mode == SimGearboxMode::MANUAL);
        const bool clutch_down = clutch_enabled && AnyTouchInCircle(touches, c_clutch, btn_r, false);
        AddEvent(events, EV_TRUCK_MANUAL_CLUTCH, clutch_down ? 1.0f : 0.0f);

        auto round_button = [&](const ImVec2& c, const char* label, bool pressed) {
            MobileUi::SurfaceCircle(draw, c, btn_r,
                    pressed ? MobileUi::Col::ACCENT : MobileUi::Col::SURFACE_CONTROL, pressed);
            MobileUi::TextTrackedCentered(draw, MobileUi::FontBody(), U(34.f), c,
                    MobileUi::Col::TEXT_HI, label, 0.04f);
        };
        round_button(c_gdn, "G-", false);
        round_button(c_gup, "G+", false);

        // Clutch: disabled outside MAN, per the design's disabled state.
        if (clutch_enabled)
        {
            round_button(c_clutch, "CL", clutch_down);
        }
        else
        {
            draw->AddCircleFilled(c_clutch, btn_r, MobileUi::Col::SURFACE_DISABLED, 48);
            draw->AddCircle(c_clutch, btn_r, IM_COL32(255, 255, 255, 13), 48, U(2.f));
            MobileUi::TextTrackedCentered(draw, MobileUi::FontBody(), U(34.f), c_clutch,
                    MobileUi::Col::TEXT_DISABLED, "CL", 0.04f);
        }

        const char* mode_letter = gearbox_mode == SimGearboxMode::AUTO ? "A"
                : gearbox_mode == SimGearboxMode::SEMI_AUTO ? "S" : "M";
        const char* mode_caps = gearbox_mode == SimGearboxMode::AUTO ? "AUTO"
                : gearbox_mode == SimGearboxMode::SEMI_AUTO ? "SEMI" : "MAN";
        MobileUi::SurfaceCircle(draw, c_mode, btn_r, MobileUi::Col::SURFACE_CONTROL, false);
        MobileUi::TextTrackedCentered(draw, MobileUi::FontBody(), U(34.f),
                ImVec2(c_mode.x, c_mode.y - U(10.f)), MobileUi::Col::TEXT_HI, mode_letter, 0.0f);
        MobileUi::TextTrackedCentered(draw, MobileUi::FontMicro(), U(15.f),
                ImVec2(c_mode.x, c_mode.y + U(20.f)), MobileUi::Col::TEXT_MID, mode_caps, 0.10f);

        // Camera row, screen-anchored above the right group: hold the zoom
        // pair, tap CAM to cycle the curated views.
        {
            const float cam_r = MobileUi::Cx(48.f);
            const ImVec2 c_zout(MobileUi::CxR(448.f), MobileUi::Cx(212.f));
            const ImVec2 c_zin(MobileUi::CxR(332.f), MobileUi::Cx(212.f));
            const ImVec2 c_cam(MobileUi::CxR(216.f), MobileUi::Cx(212.f));
            const bool zoom_out = AnyTouchInCircle(touches, c_zout, cam_r, false);
            const bool zoom_in = AnyTouchInCircle(touches, c_zin, cam_r, false);
            const bool cam_tap = AnyTouchInCircle(touches, c_cam, cam_r, true);
            if (zoom_out) AddEvent(events, EV_CAMERA_ZOOM_OUT, 1.0f);
            if (zoom_in) AddEvent(events, EV_CAMERA_ZOOM_IN, 1.0f);
            if (cam_tap) AddEvent(events, EV_CAMERA_CYCLE_VEHICLE, 1.0f);
            MobileUi::SurfaceCircle(draw, c_zout, cam_r,
                    zoom_out ? MobileUi::Col::ACCENT : MobileUi::Col::SURFACE_CONTROL, zoom_out);
            MobileUi::TextTrackedCentered(draw, MobileUi::FontBody(), MobileUi::Cx(38.f), c_zout,
                    MobileUi::Col::TEXT_HI, "-", 0.0f);
            MobileUi::SurfaceCircle(draw, c_zin, cam_r,
                    zoom_in ? MobileUi::Col::ACCENT : MobileUi::Col::SURFACE_CONTROL, zoom_in);
            MobileUi::TextTrackedCentered(draw, MobileUi::FontBody(), MobileUi::Cx(38.f), c_zin,
                    MobileUi::Col::TEXT_HI, "+", 0.0f);
            MobileUi::SurfaceCircle(draw, c_cam, cam_r,
                    cam_tap ? MobileUi::Col::ACCENT : MobileUi::Col::SURFACE_CONTROL, cam_tap);
            draw->AddRect(ImVec2(c_cam.x - MobileUi::Cx(15.f), c_cam.y - MobileUi::Cx(12.f)),
                    ImVec2(c_cam.x + MobileUi::Cx(15.f), c_cam.y + MobileUi::Cx(8.f)),
                    MobileUi::Col::TEXT_HI, MobileUi::Cx(4.f), 0, MobileUi::Cx(3.f));
            draw->AddCircle(ImVec2(c_cam.x, c_cam.y - MobileUi::Cx(2.f)), MobileUi::Cx(5.f),
                    MobileUi::Col::TEXT_HI, 16, MobileUi::Cx(3.f));
            MobileUi::TextTrackedCentered(draw, MobileUi::FontMicro(), MobileUi::Cx(13.f),
                    ImVec2(c_cam.x, c_cam.y + MobileUi::Cx(30.f)), MobileUi::Col::TEXT_MID, "CAM", 0.12f);
        }

        // Pedals: 136x288 r68, centres aligned under the shift buttons.
        const ImVec2 brake_min = at(132.f, 124.f);
        const ImVec2 brake_max(brake_min.x + U(136.f), brake_min.y + U(288.f));
        const ImVec2 gas_min = at(284.f, 124.f);
        const ImVec2 gas_max(gas_min.x + U(136.f), gas_min.y + U(288.f));
        const bool braking = AnyTouchInRect(touches, brake_min, brake_max, false);
        const bool accelerating = AnyTouchInRect(touches, gas_min, gas_max, false);
        AddEvent(events, EV_TRUCK_BRAKE, braking ? 1.0f : 0.0f);
        AddEvent(events, EV_TRUCK_ACCELERATE,
                accelerating ? 1.0f : (m_auto_accelerate ? 0.62f : 0.0f));

        MobileUi::Surface(draw, brake_min, brake_max, U(68.f),
                braking ? MobileUi::Col::ACCENT : MobileUi::Col::SURFACE_CONTROL, braking);
        draw->AddCircle(ImVec2((brake_min.x + brake_max.x) * 0.5f, brake_min.y + U(96.f)),
                U(22.f), MobileUi::Col::TEXT_HI, 32, U(5.f));
        MobileUi::TextTrackedCentered(draw, MobileUi::FontBody(), U(26.f),
                ImVec2((brake_min.x + brake_max.x) * 0.5f, brake_max.y - U(34.f)),
                MobileUi::Col::TEXT_HI, "BRAKE", 0.10f);

        MobileUi::Surface(draw, gas_min, gas_max, U(68.f),
                accelerating ? MobileUi::Col::ACCENT : MobileUi::Col::SURFACE_CONTROL, accelerating);
        const float gx = (gas_min.x + gas_max.x) * 0.5f;
        const float gy = gas_min.y + U(88.f);
        draw->AddTriangleFilled(ImVec2(gx, gy), ImVec2(gx - U(24.f), gy + U(32.f)),
                ImVec2(gx + U(24.f), gy + U(32.f)), MobileUi::Col::TEXT_HI);
        MobileUi::TextTrackedCentered(draw, MobileUi::FontBody(), U(26.f),
                ImVec2(gx, gas_max.y - U(34.f)), MobileUi::Col::TEXT_HI,
                m_auto_accelerate ? "AUTO" : "GO", 0.10f);

        this->DrawGearSpeedPill(draw, player_gfx_actor);
    }
    else if (driveable == ActorType::AIRPLANE)
    {
        TouchSample stick;
        float x = 0.0f;
        float y = 0.0f;
        if (AnyTouchInCircle(touches, wheel, radius * 1.25f, false, &stick))
        {
            x = Clamp((stick.x - wheel.x) / radius, -1.0f, 1.0f);
            y = Clamp((stick.y - wheel.y) / radius, -1.0f, 1.0f);
        }
        AddEvent(events, EV_AIRPLANE_STEER_LEFT, std::max(-x, 0.0f));
        AddEvent(events, EV_AIRPLANE_STEER_RIGHT, std::max(x, 0.0f));
        AddEvent(events, EV_AIRPLANE_ELEVATOR_UP, std::max(-y, 0.0f));
        AddEvent(events, EV_AIRPLANE_ELEVATOR_DOWN, std::max(y, 0.0f));
        DrawCircle(draw, wheel, radius, "YOKE", x != 0.0f || y != 0.0f);

        const ImVec2 slider_min(pedals.x - 42.0f * scale, pedals.y - 100.0f * scale);
        const ImVec2 slider_max(pedals.x + 42.0f * scale, pedals.y + 100.0f * scale);
        TouchSample slider_touch;
        if (AnyTouchInRect(touches, slider_min, slider_max, false, &slider_touch))
            m_air_throttle = Clamp((slider_max.y - slider_touch.y) / (slider_max.y - slider_min.y), 0.0f, 1.0f);
        AddEvent(events, EV_AIRPLANE_THROTTLE_AXIS, m_air_throttle);
        DrawRect(draw, slider_min, slider_max, "THR", m_air_throttle > 0.01f);
        const float marker_y = slider_max.y - m_air_throttle * (slider_max.y - slider_min.y);
        draw->AddLine(ImVec2(slider_min.x, marker_y), ImVec2(slider_max.x, marker_y),
                IM_COL32(25, 137, 203, 255), 7.0f);
    }
    else if (driveable == ActorType::BOAT)
    {
        TouchSample steer_touch;
        float steering = 0.0f;
        if (AnyTouchInCircle(touches, wheel, radius * 1.25f, false, &steer_touch))
            steering = Clamp((steer_touch.x - wheel.x) / radius, -1.0f, 1.0f);
        AddEvent(events, EV_BOAT_STEER_LEFT_AXIS, std::max(-steering, 0.0f));
        AddEvent(events, EV_BOAT_STEER_RIGHT_AXIS, std::max(steering, 0.0f));
        DrawCircle(draw, wheel, radius, "RUDDER", steering != 0.0f);

        const ImVec2 slider_min(pedals.x - 42.0f * scale, pedals.y - 100.0f * scale);
        const ImVec2 slider_max(pedals.x + 42.0f * scale, pedals.y + 100.0f * scale);
        TouchSample slider_touch;
        if (AnyTouchInRect(touches, slider_min, slider_max, false, &slider_touch))
            m_boat_throttle = Clamp((slider_max.y - slider_touch.y) / (slider_max.y - slider_min.y), 0.0f, 1.0f);
        AddEvent(events, EV_BOAT_THROTTLE_AXIS, m_boat_throttle);
        DrawRect(draw, slider_min, slider_max, "THR", m_boat_throttle > 0.01f);
    }
    else if (driveable == ActorType::MACHINE)
    {
        if (m_machinery_sliders)
        {
            const float margin = 68.0f * scale;
            const float gap = 12.0f * scale;
            const float slider_width = (width - 2.0f * margin - 7.0f * gap) / 8.0f;
            const float slider_top = height - 235.0f * scale;
            const float slider_bottom = height - 30.0f * scale;
            for (int i = 0; i < 8; ++i)
            {
                const ImVec2 minimum(margin + i * (slider_width + gap), slider_top);
                const ImVec2 maximum(minimum.x + slider_width, slider_bottom);
                TouchSample slider_touch;
                float value = 0.0f;
                if (AnyTouchInRect(touches, minimum, maximum, false, &slider_touch))
                    value = Clamp((slider_bottom - slider_touch.y) /
                            (slider_bottom - slider_top), 0.0f, 1.0f);
                AddEvent(events, EV_COMMANDS_01 + i, value);
                char label[8];
                std::snprintf(label, sizeof(label), "RAM%d", i + 1);
                DrawRect(draw, minimum, maximum, label, value > 0.0f);
                const float marker_y = slider_bottom - value * (slider_bottom - slider_top);
                draw->AddLine(ImVec2(minimum.x, marker_y), ImVec2(maximum.x, marker_y),
                        IM_COL32(25, 137, 203, 255), 6.0f);
            }
        }
        else
        {
        const ImVec2 right(pedals.x, pedals.y);
        TouchSample left_touch;
        TouchSample right_touch;
        float lx = 0.0f, ly = 0.0f, rx = 0.0f, ry = 0.0f;
        if (AnyTouchInCircle(touches, wheel, radius * 1.25f, false, &left_touch))
        {
            lx = Clamp((left_touch.x - wheel.x) / radius, -1.0f, 1.0f);
            ly = Clamp((left_touch.y - wheel.y) / radius, -1.0f, 1.0f);
        }
        if (AnyTouchInCircle(touches, right, radius * 1.25f, false, &right_touch))
        {
            rx = Clamp((right_touch.x - right.x) / radius, -1.0f, 1.0f);
            ry = Clamp((right_touch.y - right.y) / radius, -1.0f, 1.0f);
        }
        AddEvent(events, EV_COMMANDS_01, std::max(-lx, 0.0f));
        AddEvent(events, EV_COMMANDS_02, std::max(lx, 0.0f));
        AddEvent(events, EV_COMMANDS_03, std::max(-ly, 0.0f));
        AddEvent(events, EV_COMMANDS_04, std::max(ly, 0.0f));
        AddEvent(events, EV_COMMANDS_05, std::max(-rx, 0.0f));
        AddEvent(events, EV_COMMANDS_06, std::max(rx, 0.0f));
        AddEvent(events, EV_COMMANDS_07, std::max(-ry, 0.0f));
        AddEvent(events, EV_COMMANDS_08, std::max(ry, 0.0f));
        DrawCircle(draw, wheel, radius, "BOOM", lx != 0.0f || ly != 0.0f);
        DrawCircle(draw, right, radius, "HOIST", rx != 0.0f || ry != 0.0f);
        }
    }

    // Parking brake rides in the right group's empty corner so pure-touch
    // driving keeps it after the frame-2 sheet replaced the old utility list.
    if (driveable == ActorType::TRUCK)
    {
        const float S2 = MobileUi::CanvasScale() * EffectiveLayoutScale(layout.scale);
        const ImVec2 grp2(pedals.x - 222.f * S2, pedals.y - 206.f * S2);
        const ImVec2 c_park(grp2.x + 48.f * S2, grp2.y + 48.f * S2);
        const bool park_tap = AnyTouchInCircle(touches, c_park, 48.f * S2, true);
        if (park_tap)
            AddEvent(events, EV_TRUCK_PARKING_BRAKE, 1.0f);
        MobileUi::SurfaceCircle(draw, c_park, 48.f * S2,
                park_tap ? MobileUi::Col::ACCENT : MobileUi::Col::SURFACE_CONTROL, park_tap);
        MobileUi::TextTrackedCentered(draw, MobileUi::FontMicro(), std::max(15.f * S2, 14.f),
                c_park, MobileUi::Col::WARN, "P", 0.0f);
    }

    AndroidSetTouchInputEvents(events.empty() ? nullptr : &events[0], static_cast<int>(events.size()));
    m_previous_touch_ids = current_ids;
#else
    (void)player_gfx_actor;
    (void)blocked;
#endif
}

} // namespace GUI
} // namespace RoR
