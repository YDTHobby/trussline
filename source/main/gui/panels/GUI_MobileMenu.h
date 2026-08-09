/*
    This source file is part of Trussline, a fork of Rigs of Rods.

    Trussline is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.
*/

#pragma once

#include "MobileUi.h"
#include "OgreImGui.h"

#include <string>

namespace RoR {
namespace GUI {

/// The phone's one system surface: settings, vehicle info and session actions
/// behind a single full-screen window with a persistent rail.
///
/// It owns the whole screen while open and is the only ImGui window on it.
/// Every sub-view, including combo pickers, renders *inside its own rect*, so
/// two surfaces can never fight for the same region. That is not a style
/// choice: the settings window and the vehicle-info panel previously requested
/// the identical rect with no arbitration between them, and the vehicle panel
/// additionally opened on any tap near the left edge - which is where the menu
/// button lives. Overlap was structural, and a mutual-exclusion list would have
/// had to be maintained forever (see the seven conditions the touch controls
/// already carry). One owner per region removes the class of bug instead.
class MobileMenu
{
public:
    /// Rail order. The GAME block's indices are also what
    /// `GameSettings::DrawSectionBody` dispatches on.
    enum Section
    {
        SEC_VEHICLE_OVERVIEW = 0,   //!< in-sim, player actor only
        SEC_VEHICLE_STATS,
        SEC_CONTROLS,
        SEC_GRAPHICS,
        SEC_AUDIO,
        SEC_GAMEPLAY,
        SEC_INTERFACE,
        SEC_GENERAL,
        SEC_WORLD,      //!< in-sim only; gravity, time of day, water
        SEC_VEHICLES,   //!< in-sim only; the spawned actor list
        SEC_SAVES,      //!< in-sim only
        SEC_SESSION,    //!< in-sim only; the pause actions live here
        SEC_COUNT
    };

    /// `GameSettings` renders the GAME block by index; this maps a Section onto
    /// that index. Vehicle and session sections are drawn by this class.
    static int GameSectionIndex(int section) { return section - SEC_CONTROLS; }

    void Draw();

    bool IsVisible() const { return m_is_visible; }
    void SetVisible(bool v);
    void Open(Section section);

private:
    /// Two-column greedy masonry. Each card lands in whichever column is
    /// currently shorter, so cards of unequal height interlock instead of
    /// forming the ragged grid that made the old layout read as wasted space.
    struct Masonry
    {
        ImVec2 origin;      //!< screen space, top-left of the content pane
        float  col_y[2];    //!< screen space, bottom of each column
        float  col_x[2];    //!< screen space, left edge of each column
        int    Shortest() const { return (col_y[0] <= col_y[1]) ? 0 : 1; }
        float  Height() const { return (col_y[0] > col_y[1] ? col_y[0] : col_y[1]) - origin.y; }
    };

    Masonry     BeginMasonry(const ImVec2& origin) const;
    MobileUi::Card NextCard(ImDrawList* dl, Masonry& m, const char* header) const;
    void        FinishCard(Masonry& m, int column, float height) const;

    void DrawHeader(ImDrawList* dl, const ImVec2& display, bool in_sim, bool& out_close);
    void DrawRail(ImDrawList* dl, bool in_sim, bool has_actor);
    void DrawContent(ImDrawList* dl, bool in_sim);
    void DrawSessionCards(MobileUi::CardColumns& cols, ImDrawList* dl);
    void DrawWorldCards(MobileUi::CardColumns& cols, ImDrawList* dl);
    void DrawVehiclesCards(MobileUi::CardColumns& cols, ImDrawList* dl);
#ifdef __ANDROID__
    /// Install-from-file card (ROADMAP 8.3). Android-only because it is the
    /// only mod delivery path there (D-111); desktop keeps its own routes.
    void DrawModsCard(MobileUi::CardColumns& cols, ImDrawList* dl);
    /// Installed-bundle list with removal. Uninstall matters more here than on
    /// desktop: the mods directory is app-private, so a player cannot delete a
    /// bad bundle with a file manager.
    void DrawInstalledModsCard(MobileUi::CardColumns& cols, ImDrawList* dl);
    /// Consume any finished install. Called every frame the menu draws.
    void PollModInstall();
    /// Check what a freshly parsed bundle actually contributed, and remove it
    /// if nothing usable came out. Returns the line to show the player.
    std::string ValidateInstalledBundle(const std::string& bundle_path);
    std::string m_mod_install_status;
    std::string m_mod_remove_pending;  //!< Bundle awaiting remove confirmation.
#endif
    void DrawSavesCards(MobileUi::CardColumns& cols, ImDrawList* dl);

    bool m_is_visible = false;
    int  m_section = SEC_CONTROLS;

    /// Set by a combo row that wants a full-pane picker. While open it replaces
    /// the content pane, so it can never overlap anything.
    MobileUi::Picker m_picker;
};

} // namespace GUI
} // namespace RoR
