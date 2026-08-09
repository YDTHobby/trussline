/*
    This source file is part of Trussline, a fork of Rigs of Rods.

    Trussline is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.
*/

#include "GUI_MobileMenu.h"

#include "ActorManager.h"
#include "Application.h"
#include "GameContext.h"
#include "GUIManager.h"
#include "GUIUtils.h"
#include "GUI_GameMainMenu.h"
#include "GUI_GameSettings.h"
#include "GUI_MobileControls.h"
#include "GUI_VehicleInfoTPanel.h"
#include "Actor.h"
#include "GfxActor.h"
#include "SimConstants.h"
#include "SkyManager.h"
#ifdef __ANDROID__
#   include "AndroidMain.h"
#   include "CacheSystem.h"
#   include "PlatformUtils.h"
#   include <OgreFileSystemLayer.h>
#   include <algorithm>
#   include <utility>
#endif
#include "Terrain.h"
#include "Language.h"
#include "MobileUi.h"

#include <string>
#include <vector>

using namespace RoR;
using namespace GUI;
using namespace MobileUi;

namespace {

struct RailItem
{
    const char* group;  //!< nullptr continues the previous group
    const char* label;
};

// Rail order must match MobileMenu::Section.
const RailItem RAIL[] = {
    {"VEHICLE", "Overview"},
    {nullptr, "Stats"},
    {"GAME", "Controls"},
    {nullptr, "Graphics"},
    {nullptr, "Audio"},
    {nullptr, "Gameplay"},
    {nullptr, "Interface"},
    {nullptr, "General"},
    {"SESSION", "World"},
    {nullptr, "Vehicles"},
    {nullptr, "Saves"},
    {nullptr, "Session"},
};

const char* SECTION_TITLE[] = {
    "OVERVIEW", "STATS",
    "CONTROLS", "GRAPHICS", "AUDIO", "GAMEPLAY", "INTERFACE", "GENERAL",
    "WORLD", "VEHICLES", "SAVES", "SESSION",
};

const char* SECTION_GROUP[] = {
    "VEHICLE", "VEHICLE",
    "GAME", "GAME", "GAME", "GAME", "GAME", "GAME",
    "SESSION", "SESSION", "SESSION", "SESSION",
};

// Canvas geometry. Nothing sits left of x104: the reference device's landscape
// camera cutout blacks out that column.
const float HEADER_H   = 134.f;
const float BODY_Y     = 148.f;
const float BODY_H     = 540.f;
const float LEFT_X     = 104.f;
const float RIGHT_X    = 1496.f;
const float RAIL_X     = LEFT_X;
const float CONTENT_X  = 484.f;
const float CONTENT_W  = 1012.f;
const float COL_GAP    = 24.f;

} // namespace

void MobileMenu::SetVisible(bool v)
{
    m_is_visible = v;
    if (v)
    {
        // Combo rows render nothing from an empty string, and this surface can
        // be opened without the settings window ever having been shown.
        App::GetGuiManager()->GameSettings.EnsureComboItems();
    }
    else
    {
        m_picker.Close();
    }
}

void MobileMenu::Open(Section section)
{
    m_section = section;
    m_picker.Close();
    this->SetVisible(true);
}

MobileMenu::Masonry MobileMenu::BeginMasonry(const ImVec2& origin) const
{
    Masonry m;
    m.origin = origin;
    m.col_x[0] = origin.x;
    m.col_x[1] = origin.x + Cx(Metric::CARD_W + COL_GAP);
    m.col_y[0] = origin.y;
    m.col_y[1] = origin.y;
    return m;
}

Card MobileMenu::NextCard(ImDrawList* dl, Masonry& m, const char* header) const
{
    const int col = m.Shortest();
    return CardBegin(dl, ImVec2(m.col_x[col], m.col_y[col]), Metric::CARD_W, header);
}

void MobileMenu::FinishCard(Masonry& m, int column, float height) const
{
    m.col_y[column] += height + Cx(Metric::CARD_GAP);
}

void MobileMenu::DrawHeader(ImDrawList* dl, const ImVec2& display, bool in_sim, bool& out_close)
{
    (void)display;
    DrawBrandMark(dl, ImVec2(Cx(120.f), Cx(34.f)), Cx(48.f));
    TextTracked(dl, FontTitle(), Cx(44.f), ImVec2(Cx(188.f), Cx(24.f)), Col::TEXT_HI,
            SECTION_TITLE[m_section], 0.04f);
    TextTracked(dl, FontMicro(), Cx(20.f), ImVec2(Cx(190.f), Cx(86.f)), Col::TEXT_LO,
            SECTION_GROUP[m_section], 0.14f);

    // In-sim the primary control is RESUME, and it stays in the header from
    // every section - getting back to driving should never be a hunt.
    const float w = in_sim ? Cx(200.f) : Cx(80.f);
    const ImVec2 mn(CxR(104.f) - w, Cx(28.f));
    const ImVec2 mx(mn.x + w, mn.y + Cx(80.f));
    ImGui::SetCursorScreenPos(mn);
    const bool hit = ImGui::InvisibleButton("##menu-close", ImVec2(w, Cx(80.f)));
    const bool held = ImGui::IsItemActive();
    Surface(dl, mn, mx, Cx(24.f),
            in_sim ? Col::ACCENT : (held ? Col::ACCENT : Col::SURFACE_CONTROL), held);
    if (in_sim)
    {
        const float tw = TextTrackedWidth(FontBody(), Cx(30.f), "RESUME", 0.1f);
        TextTracked(dl, FontBody(), Cx(30.f),
                ImVec2((mn.x + mx.x - tw) * 0.5f, mn.y + Cx(25.f)), Col::TEXT_HI, "RESUME", 0.1f);
    }
    else
    {
        const ImVec2 c((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f);
        dl->AddLine(ImVec2(c.x - Cx(14.f), c.y - Cx(14.f)), ImVec2(c.x + Cx(14.f), c.y + Cx(14.f)),
                Col::TEXT_HI, Cx(4.f));
        dl->AddLine(ImVec2(c.x - Cx(14.f), c.y + Cx(14.f)), ImVec2(c.x + Cx(14.f), c.y - Cx(14.f)),
                Col::TEXT_HI, Cx(4.f));
    }
    if (hit)
    {
        out_close = true;
    }

    dl->AddRectFilled(ImVec2(Cx(LEFT_X), Cx(HEADER_H)), ImVec2(Cx(RIGHT_X), Cx(HEADER_H + 2.f)),
            Col::DIVIDER);
}

void MobileMenu::DrawRail(ImDrawList* dl, bool in_sim, bool has_actor)
{
    ImGui::SetCursorScreenPos(ImVec2(Cx(RAIL_X), Cx(BODY_Y)));
    ImGui::BeginChild("##menu-rail", ImVec2(Cx(Metric::RAIL_W), Cx(BODY_H)), false,
            ImGuiWindowFlags_NoBackground);
    // The child's own draw list, not the window's: a scrolling child clips its
    // draw list, and the window's is unclipped - painting rail rows into that
    // let them bleed over the header once the rail scrolled.
    dl = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    float y = origin.y;

    for (int i = 0; i < SEC_COUNT; ++i)
    {
        if ((i == SEC_SESSION || i == SEC_WORLD || i == SEC_VEHICLES || i == SEC_SAVES) && !in_sim)
        {
            continue; // nothing to act on from the main menu
        }
        if ((i == SEC_VEHICLE_OVERVIEW || i == SEC_VEHICLE_STATS) && !has_actor)
        {
            continue; // nothing to report without a vehicle
        }
        if (RAIL[i].group != nullptr)
        {
            TextTracked(dl, FontMicro(), Cx(20.f), ImVec2(origin.x + Cx(8.f), y + Cx(10.f)),
                    Col::TEXT_LO, RAIL[i].group, 0.16f);
            y += Cx(38.f);
        }

        const ImVec2 mn(origin.x, y);
        const ImVec2 mx(origin.x + Cx(Metric::RAIL_W), y + Cx(Metric::RAIL_ITEM_H));
        ImGui::SetCursorScreenPos(mn);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##rail", ImVec2(Cx(Metric::RAIL_W), Cx(Metric::RAIL_ITEM_H))))
        {
            m_section = i;
            m_picker.Close(); // a picker belongs to the section that opened it
        }
        ImGui::PopID();

        const bool active = (m_section == i);
        dl->AddRectFilled(mn, mx, active ? Col::ACCENT_WASH : IM_COL32(255, 255, 255, 8), Cx(22.f));
        dl->AddRect(mn, mx, active ? Col::ACCENT : IM_COL32(255, 255, 255, 15), Cx(22.f), 0, Cx(2.f));
        const float bar_h = Cx(active ? 30.f : 20.f);
        const float cy = (mn.y + mx.y) * 0.5f;
        dl->AddRectFilled(ImVec2(mn.x + Cx(18.f), cy - bar_h * 0.5f),
                ImVec2(mn.x + Cx(28.f), cy + bar_h * 0.5f),
                active ? Col::ACCENT : IM_COL32(255, 255, 255, 26), Cx(5.f));
        dl->AddText(FontBody(), Cx(30.f), ImVec2(mn.x + Cx(48.f), mn.y + Cx(19.f)),
                active ? Col::TEXT_HI : Col::TEXT_MID, RAIL[i].label);

        y += Cx(Metric::RAIL_PITCH);
    }

    // Rows are placed absolutely, so the layout cursor is wherever the last
    // InvisibleButton left it. Put it back before reserving, or the child
    // measures the content twice and grows a scrollbar it does not need.
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(Cx(Metric::RAIL_W), y - origin.y));
    ImGui::EndChild();
}

void MobileMenu::DrawContent(ImDrawList* dl, bool in_sim)
{
    const ImVec2 pane_mn(Cx(CONTENT_X), Cx(BODY_Y));
    const ImVec2 pane_mx(Cx(CONTENT_X + CONTENT_W), Cx(BODY_Y + BODY_H));

    if (m_picker.IsOpen())
    {
        // The picker replaces the pane rather than opening a popup. That is the
        // rule that makes overlap impossible: nothing can render outside this
        // surface, because nothing is allowed to be its own window.
        std::vector<std::string> storage;
        std::vector<const char*> items;
        const int count = SplitComboItems(m_picker.values.c_str(), storage, items);
        const int result = PickerPane(dl, pane_mn, pane_mx, m_picker.title.c_str(),
                count > 0 ? &items[0] : nullptr, count, m_picker.cvar->getInt());
        if (result >= 0 && result < count)
        {
            m_picker.cvar->setVal(result);
            m_picker.Close();
        }
        else if (result == -2)
        {
            m_picker.Close();
        }
        return;
    }

    ImGui::SetCursorScreenPos(pane_mn);
    ImGui::BeginChild("##menu-content", ImVec2(pane_mx.x - pane_mn.x, pane_mx.y - pane_mn.y),
            false, ImGuiWindowFlags_NoBackground);
    dl = ImGui::GetWindowDrawList(); // clipped to the pane; see DrawRail
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    float used_h = 0.f;

    CardColumns cols = ColumnsBegin(origin, Metric::CARD_W, COL_GAP);
    bool laid_out = false;

    GfxActor* gfx_actor = (App::GetGameContext()->GetPlayerActor() != nullptr)
            ? App::GetGameContext()->GetPlayerActor()->GetGfxActor() : nullptr;

    if (m_section == SEC_SESSION)
    {
        this->DrawSessionCards(cols, dl);
        laid_out = true;
    }
    else if (m_section == SEC_WORLD)
    {
        this->DrawWorldCards(cols, dl);
        laid_out = true;
    }
    else if (m_section == SEC_VEHICLES)
    {
        this->DrawVehiclesCards(cols, dl);
        laid_out = true;
    }
    else if (m_section == SEC_SAVES)
    {
        this->DrawSavesCards(cols, dl);
        laid_out = true;
    }
    else if (m_section == SEC_VEHICLE_OVERVIEW)
    {
        App::GetGuiManager()->VehicleInfoTPanel.DrawMobileOverviewCards(cols, dl, gfx_actor);
        laid_out = true;
    }
    else if (m_section == SEC_VEHICLE_STATS)
    {
        App::GetGuiManager()->VehicleInfoTPanel.DrawMobileStatsCards(cols, dl, gfx_actor);
        laid_out = true;
    }
    else if (m_section == SEC_CONTROLS)
    {
        App::GetGuiManager()->MobileControls.DrawSettingsCards(cols, dl);
        laid_out = true;
    }
    else
    {
        laid_out = App::GetGuiManager()->GameSettings.DrawSectionCards(
                GameSectionIndex(m_section), cols, dl, m_picker);
    }

    if (laid_out)
    {
        used_h = ColumnsHeight(cols);
    }
    else
    {
        // Sections still awaiting conversion render their desktop body inside
        // one wide card. Framed correctly and unable to escape the surface,
        // which is what matters; they get the row treatment one at a time.
        Card card = CardBegin(dl, origin, CONTENT_W, SECTION_TITLE[m_section]);
        RowRawBegin(card, "raw", 460.f);
        App::GetGuiManager()->GameSettings.DrawSectionBody(GameSectionIndex(m_section));
        RowRawEnd(card);
        used_h = CardEnd(card);
    }

    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(pane_mx.x - pane_mn.x, used_h));
    ImGui::EndChild();
}

void MobileMenu::DrawSessionCards(CardColumns& cols, ImDrawList* dl)
{
    {
        // The pause actions. These were a separate full-screen window that had
        // to suppress the menubar and the vehicle panel to avoid colliding with
        // them; as a section they simply cannot.
        Card card = ColumnsNext(cols, dl, "SESSION");
        if (RowAction(card, "resume", "Resume", nullptr, nullptr, false))
        {
            this->SetVisible(false);
            App::GetGameContext()->PushMessage(Message(MSG_SIM_UNPAUSE_REQUESTED));
        }
        if (RowAction(card, "tomenu", "Return to menu", nullptr, nullptr, false))
        {
            this->SetVisible(false);
            App::GetGameContext()->PushMessage(Message(MSG_SIM_UNLOAD_TERRN_REQUESTED));
            App::GetGameContext()->PushMessage(Message(MSG_GUI_OPEN_MENU_REQUESTED));
        }
        if (RowAction(card, "exit", "Exit game", nullptr, nullptr, true))
        {
            App::GetGameContext()->PushMessage(Message(MSG_APP_SHUTDOWN_REQUESTED));
        }
        ColumnsCommit(cols, card);
    }

    {
        // Vehicles and saves have their own sections now. What is left is
        // tuning, vehicle AI and the developer tools - each a several-hundred
        // line body living inside TopMenubar::Draw's dropdown switch, so
        // re-skinning them is a refactor of its own rather than something to
        // rush. Until then each opens as a standalone panel: no menubar, no
        // pill, and this surface closes first so they never coexist.
        TopMenubar& bar = App::GetGuiManager()->TopMenubar;
        Card card = ColumnsNext(cols, dl, "MORE");

        auto legacy_row = [this, &card, &bar](const char* id, const char* label,
                                              TopMenubar::TopMenu menu) {
            if (!bar.IsMenuEnabled(menu))
                return;
            if (RowAction(card, id, label, "Opens the classic panel", nullptr, false))
            {
                this->SetVisible(false);
                App::GetGameContext()->PushMessage(Message(MSG_SIM_UNPAUSE_REQUESTED));
                bar.OpenLegacyMenu(menu);
            }
        };

        legacy_row("legacy_tuning", "Tuning",     TopMenubar::TopMenu::TOPMENU_TUNING);
        legacy_row("legacy_ai",     "Vehicle AI", TopMenubar::TopMenu::TOPMENU_AI);
        legacy_row("legacy_tools",  "Tools",      TopMenubar::TopMenu::TOPMENU_TOOLS);

        ColumnsCommit(cols, card);
    }

    {
        // The live knobs the menubar's Settings dropdown used to carry. They are
        // not CVar-backed the way the GAME sections are - they act on the
        // running simulation - so they belong with the session, not the setup.
        Card card = ColumnsNext(cols, dl, "LIVE SIMULATION");
        float slowmo = App::GetGameContext()->GetActorManager()->GetSimulationSpeed();
        if (RowSliderFloat(card, "slowmo", "Simulation speed", nullptr, &slowmo, 0.1f, 4.0f, "%.2fx"))
        {
            App::GetGameContext()->GetActorManager()->SetSimulationSpeed(slowmo);
        }
        DrawMRowCheckbox(card, App::gfx_sky_time_cycle, "Cycle time of day");
        DrawMRowCheckbox(card, App::io_hydro_coupling, "Speed-coupled steering");
        ColumnsCommit(cols, card);
    }
}

void MobileMenu::DrawWorldCards(CardColumns& cols, ImDrawList* dl)
{
    TerrainPtr terrain = App::GetGameContext()->GetTerrain();
    if (!terrain)
    {
        return;
    }

    {
        // Gravity is terrain state rather than a CVar, so it is set directly
        // and is not persisted - reloading the terrain restores its own value.
        Card card = ColumnsNext(cols, dl, "GRAVITY");
        static const char* const BODIES[] = {"EARTH", "MOON", "MARS", "JUPITER"};
        const float PULL[] = {DEFAULT_GRAVITY, -1.62f, -3.711f, -24.79f};
        const float current = terrain->getGravity();
        int preset = -1;
        for (int i = 0; i < 4; ++i)
        {
            if (std::fabs(current - PULL[i]) < 0.01f)
            {
                preset = i;
            }
        }
        if (RowSegmented(card, "gravbody", "Preset",
                (preset < 0) ? "Custom" : nullptr, BODIES, 4, &preset) && preset >= 0)
        {
            terrain->setGravity(PULL[preset]);
        }
        // Shown as a positive pull because "gravity -9.81" reads as a bug to
        // anyone who is not looking at the axis convention.
        float pull = -terrain->getGravity();
        if (RowSliderFloat(card, "gravity", "Strength", nullptr, &pull, 0.f, 30.f, "%.2f m/s2"))
        {
            terrain->setGravity(-pull);
        }
        RowNote(card, "Not saved - reloading the terrain restores its own gravity.");
        ColumnsCommit(cols, card);
    }

    if (terrain->getSkyManager() != nullptr)
    {
        Card card = ColumnsNext(cols, dl, "TIME OF DAY");
        float day_fraction = terrain->getSkyManager()->GetTime();
        if (RowSliderFloat(card, "tod", "Time", "0 is midnight, 0.5 is noon",
                &day_fraction, 0.f, 1.f, "%.3f"))
        {
            terrain->getSkyManager()->SetTime(day_fraction);
        }
        DrawMRowCheckbox(card, App::gfx_sky_time_cycle, "Cycle automatically");
        if (App::gfx_sky_time_cycle->getBool())
        {
            DrawMRowIntSlider(card, App::gfx_sky_time_speed, "Cycle speed", 10, 2000);
        }
        ColumnsCommit(cols, card);
    }

    {
        Card card = ColumnsNext(cols, dl, "WATER");
        DrawMRowCheckbox(card, App::gfx_water_waves, "Waves");
        ColumnsCommit(cols, card);
    }
}

void MobileMenu::DrawVehiclesCards(CardColumns& cols, ImDrawList* dl)
{
    {
        Card card = ColumnsNext(cols, dl, "SPAWN");
        if (RowAction(card, "getnew", "Get new vehicle", "Opens the vehicle selector",
                nullptr, false))
        {
            this->SetVisible(false);
            App::GetGameContext()->PushMessage(Message(MSG_SIM_UNPAUSE_REQUESTED));
            RoR::Message m(MSG_GUI_OPEN_SELECTOR_REQUESTED);
            m.payload = reinterpret_cast<void*>(new LoaderType(LT_AllBeam));
            App::GetGameContext()->PushMessage(m);
        }
        ColumnsCommit(cols, card);
    }

    {
        // The actor list is upstream's own widget, hosted rather than rewritten:
        // it carries per-actor state, remote-player grouping and its own buttons.
        Card card = ColumnsNext(cols, dl, "IN THIS SESSION");
        RowRawBegin(card, "actorlist", 300.f);
        App::GetGuiManager()->TopMenubar.DrawActorListSinglePlayer();
        RowRawEnd(card);
        ColumnsCommit(cols, card);
    }

#ifdef __ANDROID__
    this->DrawModsCard(cols, dl);
#endif
}

#ifdef __ANDROID__
namespace {

/// Why an unaccepted class was refused, in words a player can act on.
const char* RejectedClassReason(const std::string& ext)
{
    if (ext == "dashboard")
        return "custom dashboards are not supported on phone";
    if (ext == "gadget")
        return "script gadgets are not supported on phone";
    return nullptr;
}

} // namespace

std::string MobileMenu::ValidateInstalledBundle(const std::string& bundle_path)
{
    // Validate on arrival rather than at spawn. A bundle that parses into
    // nothing usable fails much later otherwise, with an error pointing at the
    // vehicle selector instead of at the file the player just chose - the same
    // shape of defect V-150 found in the downloader.
    //
    // Counted per *class*, not as a total, and that distinction came from
    // testing against real content. XBGTfalcon.zip holds 5 .truck files and 4
    // .skin files, but its skin files carry 132 individual paint schemes
    // between them, and the cache makes an entry per skin. A truthful "137
    // items added" told the player nothing they could act on; "5 vehicles, 132
    // skins" describes what they actually got.
    int vehicles = 0, terrains = 0, skins = 0, parts = 0, assets = 0;
    int rejected = 0;
    std::string rejected_reason;

    for (const CacheEntryPtr& entry : App::GetCacheSystem()->GetEntries())
    {
        if (entry == nullptr || entry->resource_bundle_path != bundle_path)
            continue;

        const std::string& ext = entry->fext;
        if (ext == "truck" || ext == "car" || ext == "boat" || ext == "airplane"
            || ext == "trailer" || ext == "load" || ext == "train"
            || ext == "machine" || ext == "fixed")
            ++vehicles;
        else if (ext == "terrn2")
            ++terrains;
        else if (ext == "skin")
            ++skins;
        else if (ext == "addonpart" || ext == "tuneup")
            ++parts;
        else if (ext == "assetpack")
            ++assets;
        else
        {
            ++rejected;
            const char* reason = RejectedClassReason(ext);
            if (reason != nullptr && rejected_reason.empty())
                rejected_reason = reason;
        }
    }

    const int accepted = vehicles + terrains + skins + parts + assets;
    if (accepted > 0)
    {
        auto part = [](int n, const char* one, const char* many) {
            return std::to_string(n) + " " + (n == 1 ? one : many);
        };
        std::vector<std::string> bits;
        if (vehicles > 0) bits.push_back(part(vehicles, "vehicle", "vehicles"));
        if (terrains > 0) bits.push_back(part(terrains, "map", "maps"));
        if (skins > 0)    bits.push_back(part(skins, "skin", "skins"));
        if (parts > 0)    bits.push_back(part(parts, "part", "parts"));
        // Asset packs are a dependency, not something the player chose; they
        // are counted so the total is honest but never named as a headline.
        if (assets > 0 && bits.empty()) bits.push_back(part(assets, "asset pack", "asset packs"));

        std::string text = "Installed - ";
        for (size_t i = 0; i < bits.size(); ++i)
        {
            if (i > 0) text += (i + 1 == bits.size()) ? " and " : ", ";
            text += bits[i];
        }
        text += ".";

        if (rejected > 0)
        {
            // Partial acceptance is normal: a vehicle pack may ship a dashboard
            // alongside the truck. Keep the bundle, say what was skipped.
            text += " Skipped " + std::to_string(rejected)
                  + (rejected == 1 ? " item" : " items");
            if (!rejected_reason.empty())
                text += " - " + rejected_reason;
            text += ".";
        }
        return text;
    }

    // Nothing usable. Remove the file instead of leaving a bundle that the
    // cache will re-scan and re-reject on every launch.
    Ogre::FileSystemLayer::removeFile(bundle_path);
    App::GetGameContext()->PushMessage(Message(MSG_APP_MODCACHE_UPDATE_REQUESTED));

    if (rejected > 0)
    {
        std::string text = "Not installed: this bundle contains only content Trussline does "
                           "not use on phone";
        if (!rejected_reason.empty())
            text += " (" + rejected_reason + ")";
        return text + ".";
    }
    return "Not installed: no vehicle, map or skin was found inside. It may be a mod "
           "for a different game, or a pack that needs unzipping first.";
}

void MobileMenu::DrawModsCard(CardColumns& cols, ImDrawList* dl)
{
    Card card = ColumnsNext(cols, dl, "MODS");

    if (RowAction(card, "installmod", "Install from file",
            "Pick a mod .zip you have downloaded", nullptr, false))
    {
        if (!RoR::AndroidRequestModInstall())
        {
            m_mod_install_status = "Could not open the file picker on this device.";
        }
        else
        {
            m_mod_install_status = "Choose a .zip in the file picker...";
        }
    }

    // A standing notice rather than a modal on every install. The wording is
    // per-content-class on purpose: a blanket "mods can be dangerous" warning on
    // everything trains people to dismiss it, and then it carries no information
    // on the install that actually mattered. Verified against the parsers
    // (D-111): terrains carry a [Scripts] section and vehicles a `scripts`
    // block, while skins, addonparts and tuneups structurally cannot - the
    // addonpart parser runs an allow-list that has no scripts keyword.
    RowValue(card, "Vehicles & terrains", "may run scripts");
    RowValue(card, "Skins, parts, tuneups", "data only");
    RowNote(card,
        "Vehicle and terrain mods can include scripts - that is how races, "
        "missions and gauges work. Trussline confines what a script can reach, "
        "but you are still choosing to run code from whoever made the mod. "
        "Only install content you are willing to trust.");

    if (!m_mod_install_status.empty())
    {
        RowNote(card, m_mod_install_status.c_str(), Col::ACCENT);
    }

    ColumnsCommit(cols, card);

    this->DrawInstalledModsCard(cols, dl);
}

void MobileMenu::DrawInstalledModsCard(CardColumns& cols, ImDrawList* dl)
{
    // Collect one row per *bundle*, not per entry: a pack with four trucks in
    // it is one thing the player installed and one thing they can remove.
    const std::string mods_dir = PathCombine(App::sys_user_dir->getStr(), "mods");
    std::vector<std::pair<std::string, std::string>> bundles; // path, display

    for (const CacheEntryPtr& entry : App::GetCacheSystem()->GetEntries())
    {
        if (entry == nullptr || entry->resource_bundle_path.empty())
            continue;
        if (entry->resource_bundle_path.compare(0, mods_dir.size(), mods_dir) != 0)
            continue; // shipped base content, not user-installed

        auto found = std::find_if(bundles.begin(), bundles.end(),
                [&entry](const std::pair<std::string, std::string>& b)
                { return b.first == entry->resource_bundle_path; });
        if (found == bundles.end())
        {
            const std::string& path = entry->resource_bundle_path;
            const size_t slash = path.find_last_of("/\\");
            bundles.emplace_back(path,
                    slash == std::string::npos ? path : path.substr(slash + 1));
        }
    }

    if (bundles.empty())
    {
        return; // nothing installed; an empty card would just be noise
    }

    Card card = ColumnsNext(cols, dl, "INSTALLED MODS");
    for (const auto& bundle : bundles)
    {
        if (RowAction(card, bundle.first.c_str(), bundle.second.c_str(),
                "Tap to remove", nullptr, false))
        {
            m_mod_remove_pending = bundle.first;
        }
    }

    if (!m_mod_remove_pending.empty())
    {
        RowNote(card, "Remove this mod? Anything using it will stop working.");
        if (RowAction(card, "confirmremove", "Remove", nullptr, nullptr, false))
        {
            Ogre::FileSystemLayer::removeFile(m_mod_remove_pending);
            RoR::LogFormat("[RoR|ModInstall] Removed bundle '%s'", m_mod_remove_pending.c_str());
            m_mod_remove_pending.clear();
            App::GetGameContext()->PushMessage(Message(MSG_APP_MODCACHE_UPDATE_REQUESTED));
            // Honest rather than reassuring: OGRE may still hold the archive
            // open for a bundle whose content is loaded right now, so the entry
            // can linger in the selector until the next launch.
            m_mod_install_status = "Removed. If it is still listed, restart the game.";
        }
        if (RowAction(card, "cancelremove", "Keep it", nullptr, nullptr, false))
        {
            m_mod_remove_pending.clear();
        }
    }

    ColumnsCommit(cols, card);
}

void MobileMenu::PollModInstall()
{
    std::string path, message;
    switch (RoR::AndroidPollModInstall(path, message))
    {
    case RoR::AndroidModInstallState::INSTALLED:
        // Hand the bundle to the cache exactly as the download path did after
        // its rename, so an installed-from-file mod and a downloaded one reach
        // the game through the same code.
        App::GetCacheSystem()->ParseSingleZip(path);
        m_mod_install_status = ValidateInstalledBundle(path);
        RoR::LogFormat("[RoR|ModInstall] Installed bundle '%s': %s",
                path.c_str(), m_mod_install_status.c_str());
        break;

    case RoR::AndroidModInstallState::FAILED:
        m_mod_install_status = message;
        RoR::LogFormat("[RoR|ModInstall] Refused: %s", message.c_str());
        break;

    case RoR::AndroidModInstallState::CANCELLED:
        // Dismissing the picker is not an error and gets no message.
        m_mod_install_status.clear();
        break;

    case RoR::AndroidModInstallState::NONE:
        break;
    }
}
#endif // __ANDROID__

void MobileMenu::DrawSavesCards(CardColumns& cols, ImDrawList* dl)
{
    TopMenubar& bar = App::GetGuiManager()->TopMenubar;
    ActorManager* actors = App::GetGameContext()->GetActorManager();

    {
        Card card = ColumnsNext(cols, dl, "QUICK");
        if (RowAction(card, "quicksave", "Quicksave", nullptr, nullptr, false))
        {
            actors->SaveScene(bar.GetQuicksaveName());
            this->SetVisible(false);
            App::GetGameContext()->PushMessage(Message(MSG_SIM_UNPAUSE_REQUESTED));
        }
        if (bar.HasQuickload() && RowAction(card, "quickload", "Quickload", nullptr, nullptr, false))
        {
            actors->LoadScene(bar.GetQuicksaveName());
            this->SetVisible(false);
            App::GetGameContext()->PushMessage(Message(MSG_SIM_UNPAUSE_REQUESTED));
        }
        ColumnsCommit(cols, card);
    }

    {
        Card card = ColumnsNext(cols, dl, "SAVE TO SLOT");
        for (int i = 1; i <= 5; ++i)
        {
            char id[16];
            std::snprintf(id, sizeof(id), "save%d", i);
            char label[32];
            std::snprintf(label, sizeof(label), "Slot %d", i);
            const std::string& name = bar.GetSavegameName(i);
            if (RowAction(card, id, label, nullptr,
                    name.empty() ? "Empty" : name.c_str(), false))
            {
                actors->SaveScene(Ogre::StringUtil::format("quicksave-%d.sav", i));
                this->SetVisible(false);
                App::GetGameContext()->PushMessage(Message(MSG_SIM_UNPAUSE_REQUESTED));
            }
        }
        ColumnsCommit(cols, card);
    }

    {
        Card card = ColumnsNext(cols, dl, "LOAD FROM SLOT");
        bool any = false;
        for (int i = 1; i <= 5; ++i)
        {
            const std::string& name = bar.GetSavegameName(i);
            if (name.empty())
            {
                continue;
            }
            any = true;
            char id[16];
            std::snprintf(id, sizeof(id), "load%d", i);
            char label[32];
            std::snprintf(label, sizeof(label), "Slot %d", i);
            if (RowAction(card, id, label, nullptr, name.c_str(), false))
            {
                this->SetVisible(false);
                App::GetGameContext()->PushMessage(RoR::Message(MSG_SIM_LOAD_SAVEGAME_REQUESTED,
                        Ogre::StringUtil::format("quicksave-%d.sav", i)));
            }
        }
        if (!any)
        {
            RowNote(card, "No saved games yet.");
        }
        ColumnsCommit(cols, card);
    }
}

void MobileMenu::Draw()
{
    if (!m_is_visible)
    {
        return;
    }

#ifdef __ANDROID__
    // Before laying anything out, so an install that completed while the picker
    // was up is reflected in this frame rather than the next one.
    this->PollModInstall();
#endif

    const ImVec2 display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(0.f, 0.f));
    ImGui::SetNextWindowSize(display);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
    ImGui::Begin("##trussline-mobile-menu", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);

    // Rows sit at pitch == height, so ImGui's global 10px touch padding would
    // overlap adjacent hit rects and let a tap near a row's bottom edge fire
    // the row below it. It is not a StyleVar, so it has to be saved and put
    // back by hand.
    const ImVec2 saved_touch_pad = ImGui::GetStyle().TouchExtraPadding;
    ImGui::GetStyle().TouchExtraPadding = ImVec2(0.f, 0.f);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const bool in_sim = (App::app_state->getEnum<AppState>() == AppState::SIMULATION);
    dl->AddRectFilled(ImVec2(0.f, 0.f), display,
            in_sim ? Col::SCRIM_WORLD : IM_COL32(6, 12, 15, 255));

    bool close_requested = false;
    this->DrawHeader(dl, display, in_sim, close_requested);
    this->DrawRail(dl, in_sim, App::GetGameContext()->GetPlayerActor() != nullptr);
    this->DrawContent(dl, in_sim);

    ImGui::GetStyle().TouchExtraPadding = saved_touch_pad;
    ImGui::End();
    ImGui::PopStyleVar();

    if (close_requested)
    {
        this->SetVisible(false);
        if (in_sim)
        {
            App::GetGameContext()->PushMessage(Message(MSG_SIM_UNPAUSE_REQUESTED));
        }
        else
        {
            // Closing settings from the main menu has to put the home page
            // back, or the player is left on an empty screen.
            App::GetGuiManager()->GameMainMenu.SetVisible(true);
        }
    }
}
