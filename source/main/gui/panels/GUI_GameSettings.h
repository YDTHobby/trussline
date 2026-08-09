/*
    This source file is part of Rigs of Rods
    Copyright 2016-2020 Petr Ohlidal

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

#pragma once

#include "Application.h"
#include "MobileUi.h"
#include "OgreImGui.h"

namespace RoR {
namespace GUI {

class GameSettings
{
public:
    void Draw();

    bool IsVisible() const { return m_is_visible; }
    void SetVisible(bool v);

    /// Renders one desktop tab body by index, for the phone menu to host inside
    /// a card while that section is still awaiting conversion. Index order
    /// matches `MobileMenu::Section`'s GAME group.
    /// @note Mirrored for the phone layout in GUI_MobileMenu.cpp.
    void DrawSectionBody(int section);

    /// Builds the cached '\0'-separated combo strings if they are not built
    /// yet. Idempotent, and required before any section is rendered - combo
    /// rows draw nothing at all from an empty string.
    void EnsureComboItems();

    /// The phone layout of one section, as cards. Returns false when that
    /// section has no card layout yet and the caller should fall back to
    /// `DrawSectionBody`. Every CVar, conditional and build guard here mirrors
    /// the desktop body of the same name - keep them in step.
    bool DrawSectionCards(int section, MobileUi::CardColumns& cols, ImDrawList* dl,
            MobileUi::Picker& picker);

    CacheCategoryId default_dash_being_selected = CID_None;

private:
    void DrawRenderSystemSettings();
    void DrawGeneralSettings();
    void DrawGameplaySettings();
    void DrawUiSettings();
    void DrawGraphicsSettings();
    void DrawAudioSettings();
    void DrawControlSettings();
    void DrawDiagSettings();

    // UI settings
    const float UI_SELECTOR_WIDTH = 275.0f;
    void DrawUiPresetCombo();
    void DrawUiDefaultDashboard(CacheEntryPtr& entry, CVar* cvar, CacheCategoryId category_id, const std::string& label);
    CacheEntryPtr m_ui_known_dash_truck;
    CacheEntryPtr m_ui_known_dash_boat;

    // GUI state
    bool m_is_visible = false;
    ImVec2 m_window_size = ImVec2(0, 0);

    // Buffers for text input boxes
    Str<1000> m_buf_diag_preset_terrain;
    Str<1000> m_buf_diag_preset_vehicle;
    Str<1000> m_buf_diag_preset_veh_config;
    Str<1000> m_buf_app_extra_mod_dir;
    Str<1000> m_buf_io_outgauge_ip;
    Str<1000> m_buf_audio_default_efx_preset;
    Str<1000> m_buf_audio_force_listener_efx_preset;

    // Pre-formatted combobox items
    std::string m_combo_items_gearbox_mode;
    std::string m_combo_items_light_sources;
    std::string m_combo_items_shadow_type;
    std::string m_combo_items_sky_mode;
    std::string m_combo_items_tex_filter;
    std::string m_combo_items_vegetation;
    std::string m_combo_items_water_mode;
    std::string m_combo_items_extcam_mode;
    std::string m_combo_items_input_grab;
    std::string m_combo_items_efx_reverb_engine;
    std::string m_cached_uipreset_combo_string;

    // Render settings
    bool m_render_must_restart = false;
    float m_bump_height = 0.0f;
};

} // namespace GUI
} // namespace RoR
