/*
    This source file is part of Trussline, a fork of Rigs of Rods.

    Trussline is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.
*/

#pragma once

#include "MobileUi.h"

#include <set>
#include <vector>

struct ImDrawList;

namespace RoR {

class GfxActor;

namespace GUI {

/// One finger from GameActivity's pointer snapshot, in display pixels.
/// `id` is the Android pointer id and is stable for the life of the touch.
struct TouchSample
{
    int id;
    float x;
    float y;
    bool is_new;
};

/// Raw multi-touch simulation overlay. Dear ImGui only models one mouse
/// pointer, so simultaneous steering/pedal/machinery input is intentionally
/// hit-tested against GameActivity's complete pointer snapshot instead.
class MobileControls
{
public:
    void Draw(GfxActor* player_gfx_actor, bool blocked);
    void DrawSettings();

    /// The Controls section of the phone menu, as cards in the caller's column
    /// layout. `DrawSettings` above is the stock-widget version kept for the
    /// desktop settings window.
    /// @note Mirrored for the phone layout; see GUI_MobileMenu.cpp.
    void DrawSettingsCards(MobileUi::CardColumns& cols, ImDrawList* dl);

    void ResetInput();

private:
    struct LayoutPreset
    {
        float scale;
        float wheel_x;
        float wheel_y;
        float pedals_x;
        float pedals_y;
    };

    void EnsureLoaded();
    void Load();
    void Save();
    void RestoreDefaults();
    void RestoreLayoutDefaults(int layout_index);

    /// Gear + speed readout that replaces the legacy gauge overlay on a phone.
    /// Screen-anchored, so it is not part of the movable control groups.
    void DrawGearSpeedPill(ImDrawList* draw, GfxActor* player_gfx_actor);

    /// Steering. The pad has no fixed position: the first finger to land
    /// anywhere in the left zone captures steering, a slider materialises under
    /// it, and left/right travel from that point is the steer value until the
    /// finger lifts. Returns -1..+1. Draws itself.
    float UpdateSteerPad(ImDrawList* draw, const std::vector<TouchSample>& touches,
            const std::set<int>& current_ids);

    bool m_loaded = false;
    bool m_drawer_open = false;
    bool m_edit_layout = false;
    bool m_auto_accelerate = false;
    bool m_machinery_sliders = false;
    int m_active_layout = 0;
    LayoutPreset m_layouts[4];
    float m_air_throttle = 0.0f;
    float m_boat_throttle = 0.0f;
    int m_layout_drag_target = 0;
    int m_layout_drag_pointer = -1;
    std::set<int> m_previous_touch_ids;

    // Steer pad. `m_steer_pointer` is the captured Android pointer id, -1 when
    // idle; the origin is where that finger first landed, in display px.
    int m_steer_pointer = -1;
    float m_steer_origin_x = 0.0f;
    float m_steer_origin_y = 0.0f;
    float m_steer_value = 0.0f;  //!< -1..+1, survives release for the decay
    float m_steer_alpha = 0.0f;  //!< 0..1 fade of the whole widget
    float m_steer_hint_timer = 0.0f;
};

} // namespace GUI
} // namespace RoR
