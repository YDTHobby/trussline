/*
    This source file is part of Rigs of Rods
    Copyright 2005-2012 Pierre-Michel Ricordel
    Copyright 2007-2012 Thomas Fischer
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
/// @author Petr Ohlidal
/// @date   06/2017

#include "GUI_GameMainMenu.h"
#include <fmt/format.h>

#include "Application.h"
#include "CacheSystem.h"
#include "GameContext.h"
#include "GUIManager.h"
#include "GUIUtils.h"
#include "GUI_MainSelector.h"
#include "Language.h"
#include "MobileUi.h"

#include "PlatformUtils.h"
#include "RoRVersion.h"
#include "RoRnet.h" // for version string

#include <algorithm>
#include <vector>

using namespace RoR;
using namespace GUI;

void GameMainMenu::Draw()
{
    this->DrawMenuPanel();
    if (App::app_state->getEnum<AppState>() == AppState::MAIN_MENU)
    {
        // The mobile home page carries the version under the wordmark instead.
        if (!MobileUi::IsEnabled())
        {
            this->DrawVersionBox();
        }
        if (cache_updated)
        {
            this->DrawNoticeBox();
        }
    }
}

void GameMainMenu::CacheUpdatedNotice()
{
  cache_updated = true;
}

void GameMainMenu::DrawMobileHome()
{
    // Design frame 6, transcribed in canvas space. One fullscreen host window;
    // everything is draw-list painting with invisible buttons over it.
    using namespace MobileUi;
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(display);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("Trussline home", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
            ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // Backdrop: radial-ish dark wash (two flat layers) + the accent lattice
    // strip along the bottom 420. The design is explicit that this is UI, not
    // the world - the menu scene behind stays hidden.
    dl->AddRectFilled(ImVec2(0, 0), display, IM_COL32(6, 12, 15, 255));
    dl->AddRectFilled(ImVec2(0, 0), ImVec2(display.x * 0.62f, display.y * 0.55f), IM_COL32(12, 26, 32, 255));
    dl->AddRectFilled(ImVec2(0, display.y * 0.30f), ImVec2(display.x, display.y), IM_COL32(4, 8, 10, 200));
    {
        const float top = display.y - Cx(420.f);
        const ImU32 lattice = IM_COL32(26, 138, 204, 26);
        for (float x = -Cx(420.f); x < display.x; x += Cx(74.f))
        {
            dl->AddLine(ImVec2(x, display.y), ImVec2(x + Cx(136.f), top), lattice, 1.0f);
            dl->AddLine(ImVec2(x + Cx(136.f), display.y), ImVec2(x, top), lattice, 1.0f);
        }
        dl->AddLine(ImVec2(0, top), ImVec2(display.x, top), IM_COL32(26, 138, 204, 46), 1.0f);
    }

    // Brand block, shifted right of the camera cutout (device left ~92px).
    DrawBrandMark(dl, ImVec2(Cx(120.f), Cx(76.f)), Cx(56.f));
    TextTracked(dl, FontBrand(), Cx(88.f), ImVec2(Cx(192.f), Cx(58.f)), Col::TEXT_HI, "TRUSSLINE", 0.02f);
    const std::string version_line = fmt::format("Version {}", ROR_VERSION_STRING);
    dl->AddText(FontMicro(), Cx(21.f), ImVec2(Cx(196.f), Cx(160.f)), Col::TEXT_LO, version_line.c_str());

    // Nav list: 80,226  440 wide, items 88 r28 gap 10.
    const bool has_autosave = FileExists(PathCombine(App::sys_savegames_dir->getStr(), "autosave.sav"));
    // Design-authored labels; `_LC` here returns a temporary whose c_str dies
    // before the draw list is rendered, so these stay literals.
    struct NavItem { const char* label; const char* meta; bool accent; bool danger; int action; };
    std::vector<NavItem> items;
    if (has_autosave)
        items.push_back({"Continue", "AUTOSAVE", true, false, 0});
    items.push_back({"Single Player", "", !has_autosave, false, 1});
    items.push_back({"Settings", "", false, false, 2});
    items.push_back({"About", "", false, false, 3});
    items.push_back({"Exit", "", false, true, 4});

    float ny = Cx(226.f);
    for (const NavItem& item : items)
    {
        const ImVec2 mn(Cx(120.f), ny);
        const ImVec2 mx(mn.x + Cx(440.f), ny + Cx(88.f));
        ImGui::SetCursorScreenPos(mn);
        ImGui::InvisibleButton(item.label, ImVec2(mx.x - mn.x, mx.y - mn.y));
        const bool held = ImGui::IsItemActive();
        const bool tapped = ImGui::IsItemDeactivated() && ImGui::IsItemHovered();
        const ImU32 fill = (item.accent || held) ? Col::ACCENT : Col::SURFACE_PANEL;
        Surface(dl, mn, mx, Cx(28.f), fill, item.accent || held);
        dl->AddRectFilled(ImVec2(mn.x + Cx(24.f), mn.y + Cx(24.f)),
                ImVec2(mn.x + Cx(32.f), mn.y + Cx(64.f)),
                (item.accent || held) ? Col::TEXT_HI : Col::ACCENT, Cx(4.f));
        const ImU32 label_col = item.danger ? Col::DANGER : Col::TEXT_HI;
        dl->AddText(FontTitle(), Cx(34.f),
                ImVec2(mn.x + Cx(56.f), mn.y + Cx(27.f)), label_col, item.label);
        if (item.meta[0] != '\0')
        {
            const float mw = TextTrackedWidth(FontMicro(), Cx(20.f), item.meta, 0.14f);
            TextTracked(dl, FontMicro(), Cx(20.f),
                    ImVec2(mx.x - Cx(24.f) - mw, mn.y + Cx(35.f)),
                    item.accent ? IM_COL32(255, 255, 255, 190) : Col::TEXT_LO, item.meta, 0.14f);
        }
        if (tapped)
        {
            switch (item.action)
            {
            case 0:
                App::GetGameContext()->PushMessage(Message(MSG_SIM_LOAD_SAVEGAME_REQUESTED, "autosave.sav"));
                this->SetVisible(false);
                break;
            case 1: {
                this->SetVisible(false);
                RoR::Message m(MSG_GUI_OPEN_SELECTOR_REQUESTED);
                m.payload = reinterpret_cast<void*>(new LoaderType(LT_Terrain));
                App::GetGameContext()->PushMessage(m);
                break;
            }
            case 2:
                App::GetGuiManager()->GameSettings.SetVisible(true);
                this->SetVisible(false);
                break;
            case 3:
                App::GetGuiManager()->GameAbout.SetVisible(true);
                this->SetVisible(false);
                break;
            case 4:
                App::GetGameContext()->PushMessage(Message(MSG_APP_SHUTDOWN_REQUESTED));
                this->SetVisible(false);
                break;
            }
        }
        ny += Cx(98.f);
    }

    // Terrain cards: header 592,76; grid 592,136, 4 x 2 of 212x244 r24 gap 20.
    CacheQuery query;
    query.cqy_filter_type = LT_Terrain;
    App::GetCacheSystem()->Query(query);
    const int max_cards = 8;
    const int count = std::min(static_cast<int>(query.cqy_results.size()), max_cards);

    TextTracked(dl, FontMicro(), Cx(26.f), ImVec2(Cx(592.f), Cx(80.f)), Col::TEXT_MID, "TERRAINS", 0.16f);
    const std::string count_text = fmt::format("{}", query.cqy_results.size());
    dl->AddText(FontBody(), Cx(26.f), ImVec2(Cx(1470.f), Cx(76.f)), Col::TEXT_LO, count_text.c_str());

    for (int i = 0; i < count; ++i)
    {
        CacheEntryPtr entry = query.cqy_results[i].cqr_entry;
        const int col = i % 4, row = i / 4;
        const ImVec2 mn(Cx(592.f + col * 232.f), Cx(136.f + row * 264.f));
        const ImVec2 mx(mn.x + Cx(212.f), mn.y + Cx(244.f));
        ImGui::SetCursorScreenPos(mn);
        ImGui::PushID(i);
        ImGui::InvisibleButton("##terrain", ImVec2(mx.x - mn.x, mx.y - mn.y));
        const bool held = ImGui::IsItemActive();
        const bool tapped = ImGui::IsItemDeactivated() && ImGui::IsItemHovered();
        ImGui::PopID();

        Surface(dl, mn, mx, Cx(24.f), held ? Col::ACCENT_WASH : Col::SURFACE_PANEL, held);
        // Colour-card thumb: sky band 54%, ground band 46%, one ridge polygon.
        const ImVec2 thumb_mn(mn.x + Cx(10.f), mn.y + Cx(10.f));
        const ImVec2 thumb_mx(mx.x - Cx(10.f), mn.y + Cx(160.f));
        const float split = thumb_mn.y + (thumb_mx.y - thumb_mn.y) * 0.54f;
        dl->AddRectFilled(thumb_mn, ImVec2(thumb_mx.x, split), IM_COL32(84, 128, 158, 255),
                Cx(16.f), ImDrawCornerFlags_Top);
        dl->AddRectFilled(ImVec2(thumb_mn.x, split), thumb_mx, IM_COL32(122, 104, 76, 255));
        const ImVec2 ridge[4] = {
            ImVec2(thumb_mn.x, split),
            ImVec2(thumb_mn.x + (thumb_mx.x - thumb_mn.x) * 0.34f, split - Cx(26.f)),
            ImVec2(thumb_mn.x + (thumb_mx.x - thumb_mn.x) * 0.70f, split - Cx(8.f)),
            ImVec2(thumb_mx.x, split - Cx(30.f)),
        };
        dl->AddPolyline(ridge, 4, IM_COL32(0, 0, 0, 97), 0, Cx(3.f));
        dl->PushClipRect(ImVec2(mn.x + Cx(12.f), mn.y), ImVec2(mx.x - Cx(12.f), mx.y), true);
        dl->AddText(FontBody(), Cx(24.f), ImVec2(mn.x + Cx(16.f), thumb_mx.y + Cx(14.f)),
                Col::TEXT_HI, entry->dname.c_str());
        dl->PopClipRect();
        TextTracked(dl, FontMicro(), Cx(18.f), ImVec2(mn.x + Cx(16.f), thumb_mx.y + Cx(50.f)),
                Col::TEXT_LO, "TERRAIN", 0.14f);

        if (tapped)
        {
            this->SetVisible(false);
            App::GetGameContext()->PushMessage(Message(MSG_SIM_LOAD_TERRN_REQUESTED, entry->fname));
        }
    }

    App::GetGuiManager()->RequestGuiCaptureKeyboard(ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows));
    ImGui::End();
    ImGui::PopStyleVar();
}

void GameMainMenu::DrawMenuPanel()
{
    if (MobileUi::IsEnabled() && App::app_state->getEnum<AppState>() == AppState::MAIN_MENU)
    {
        this->DrawMobileHome();
        return;
    }

    if (MobileUi::IsEnabled() && App::app_state->getEnum<AppState>() == AppState::SIMULATION)
    {
        // Pause, in the home page's visual language over a world scrim; the
        // stock grey window sat half under the camera cutout.
        using namespace MobileUi;
        const ImVec2 display = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(display);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::Begin("Trussline pause", nullptr,
                ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(ImVec2(0, 0), display, Col::SCRIM_WORLD);
        TextTracked(dl, FontTitle(), Cx(40.f), ImVec2(Cx(120.f), Cx(120.f)), Col::TEXT_HI, "PAUSED", 0.06f);

        struct PauseItem { const char* label; bool danger; int action; };
        const PauseItem pitems[3] = {
            {"Resume", false, 0}, {"Return to menu", false, 1}, {"Exit game", true, 2}};
        float py = Cx(226.f);
        for (const PauseItem& item : pitems)
        {
            const ImVec2 mn(Cx(120.f), py);
            const ImVec2 mx(mn.x + Cx(440.f), py + Cx(88.f));
            ImGui::SetCursorScreenPos(mn);
            ImGui::InvisibleButton(item.label, ImVec2(mx.x - mn.x, mx.y - mn.y));
            const bool held = ImGui::IsItemActive();
            const bool tapped = ImGui::IsItemDeactivated() && ImGui::IsItemHovered();
            Surface(dl, mn, mx, Cx(28.f), held ? Col::ACCENT : Col::SURFACE_PANEL, held);
            dl->AddRectFilled(ImVec2(mn.x + Cx(24.f), mn.y + Cx(24.f)),
                    ImVec2(mn.x + Cx(32.f), mn.y + Cx(64.f)),
                    held ? Col::TEXT_HI : Col::ACCENT, Cx(4.f));
            dl->AddText(FontTitle(), Cx(34.f), ImVec2(mn.x + Cx(56.f), mn.y + Cx(27.f)),
                    item.danger ? Col::DANGER : Col::TEXT_HI, item.label);
            if (tapped)
            {
                if (item.action == 0)
                {
                    App::GetGameContext()->PushMessage(Message(MSG_SIM_UNPAUSE_REQUESTED));
                    this->SetVisible(false);
                }
                else if (item.action == 1)
                {
                    App::GetGameContext()->PushMessage(Message(MSG_SIM_UNLOAD_TERRN_REQUESTED));
                    App::GetGameContext()->PushMessage(Message(MSG_GUI_OPEN_MENU_REQUESTED));
                }
                else
                {
                    App::GetGameContext()->PushMessage(Message(MSG_APP_SHUTDOWN_REQUESTED));
                    this->SetVisible(false);
                }
            }
            py += Cx(98.f);
        }
        App::GetGuiManager()->RequestGuiCaptureKeyboard(ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows));
        ImGui::End();
        ImGui::PopStyleVar();
        return;
    }

    // Phase 5.5: three main-menu entries cannot work on a phone and are hidden
    // rather than shipped as dead ends (MOBILE-UI-AUDIT.md). Multiplayer needs
    // the Phase 7 transport and an empty-by-design serverlist CVar; Repository
    // needs HTTPS, which Android lacks until the R-24 TLS decision; Controls is
    // the keyboard/OIS binding editor, replaced by Settings -> Mobile.
    const bool show_online_entries = !MobileUi::IsEnabled();
    const bool show_controls_entry = !MobileUi::IsEnabled();

    if (App::app_state->getEnum<AppState>() == AppState::MAIN_MENU)
    {
        title = "Main menu";
        m_num_buttons = 4; // Single player, Settings, About, Exit
        if (show_online_entries) { m_num_buttons += 2; } // Multiplayer, Repository
        if (show_controls_entry) { m_num_buttons += 1; }
        if (FileExists(PathCombine(App::sys_savegames_dir->getStr(), "autosave.sav")))
        {
            m_num_buttons++;
        }
    }
    else
    {
        m_num_buttons = 3; // Resume, Return to menu, Exit
        if (show_online_entries) { m_num_buttons += 1; } // Repository
        if (show_controls_entry) { m_num_buttons += 1; }
        if (App::mp_state->getEnum<MpState>() == MpState::CONNECTED)
        {
            title = "Menu";
        }
        else
        {
            title = "Pause";
        }
    }

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, BUTTON_PADDING);
    ImGui::PushStyleColor(ImGuiCol_TitleBg, ImGui::GetStyle().Colors[ImGuiCol_TitleBgActive]);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, WINDOW_BG_COLOR);
    ImGui::PushStyleColor(ImGuiCol_Button, BUTTON_BG_COLOR);

    // Display in bottom left corner for single-screen setups and centered for multi-screen (typically 3-screen) setups.
    ImVec2 display_size = ImGui::GetIO().DisplaySize;
    if ((display_size.x > 2200.f) && (display_size.y < 1100.f)) // Silly approximate values
    {
        ImGui::SetNextWindowPosCenter();
    }
    else
    {
        // Must agree with the height actually passed to the buttons below, or the
        // bottom-anchored panel runs off-screen. `ButtonHeight()` is 0 on desktop,
        // so the original text-derived estimate is what wins there.
        const float btn_height = std::max(MobileUi::ButtonHeight(),
            ImGui::GetTextLineHeight() + (BUTTON_PADDING.y * 2));
        const float window_height = (m_num_buttons*btn_height) + (m_num_buttons*ImGui::GetStyle().ItemSpacing.y) + (2*ImGui::GetStyle().WindowPadding.y); // buttons + titlebar; 2x spacing around separator
        const float margin = display_size.y / 15.f;
        const float top = display_size.y - window_height - margin;
        ImGui::SetNextWindowPos(ImVec2(margin, top));
    }
    ImGui::SetNextWindowContentWidth(WINDOW_WIDTH * MobileUi::GetScale());
    int flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize;
    if (ImGui::Begin(_LC("MainMenu", title), nullptr, static_cast<ImGuiWindowFlags_>(flags)))
    {
        this->HandleInputEvents();

        int button_index = 0;
        ImVec2 btn_size(WINDOW_WIDTH * MobileUi::GetScale(), MobileUi::ButtonHeight());

        if (App::app_state->getEnum<AppState>() == AppState::MAIN_MENU)
        {
            if (HighlightButton(_LC("MainMenu", "Single player"), btn_size, button_index++))
            {
                this->SetVisible(false);
                RoR::Message m(MSG_GUI_OPEN_SELECTOR_REQUESTED);
                m.payload = reinterpret_cast<void*>(new LoaderType(LT_Terrain));
                App::GetGameContext()->PushMessage(m);
            }

            if (FileExists(PathCombine(App::sys_savegames_dir->getStr(), "autosave.sav")))
            {
                if ( HighlightButton(_LC("MainMenu", "Resume game"), btn_size, button_index++))
                {
                    App::GetGameContext()->PushMessage(Message(MSG_SIM_LOAD_SAVEGAME_REQUESTED, "autosave.sav"));
                    this->SetVisible(false);
                }
            }
        }
        else if (App::app_state->getEnum<AppState>() == AppState::SIMULATION)
        {
            if (HighlightButton(_LC("MainMenu", "Resume game"), btn_size, button_index++))
            {
                App::GetGameContext()->PushMessage(Message(MSG_SIM_UNPAUSE_REQUESTED));
                this->SetVisible(false);
            }
        }

        if (App::app_state->getEnum<AppState>() == AppState::MAIN_MENU)
        {
            if (show_online_entries && HighlightButton(_LC("MainMenu", "Multiplayer"), btn_size, button_index++))
            {
                App::GetGuiManager()->MultiplayerSelector.SetVisible(true);
                this->SetVisible(false);
            }

            if (show_online_entries && HighlightButton(_LC("MainMenu", "Repository"), btn_size, button_index++))
            {
                App::GetGuiManager()->RepositorySelector.SetVisible(true);
                this->SetVisible(false);
            }

            if (HighlightButton(_LC("MainMenu", "Settings"), btn_size, button_index++))
            {
                App::GetGuiManager()->GameSettings.SetVisible(true);
                this->SetVisible(false);
            }

            if (show_controls_entry && HighlightButton(_LC("MainMenu", "Controls"), btn_size, button_index++))
            {
                App::GetGuiManager()->GameControls.SetVisible(true);
                this->SetVisible(false);
            }

            if (HighlightButton(_LC("MainMenu", "About"), btn_size, button_index++))
            {
                App::GetGuiManager()->GameAbout.SetVisible(true);
                this->SetVisible(false);
            }
        }
        else if (App::app_state->getEnum<AppState>() == AppState::SIMULATION)
        {
            if (show_online_entries && HighlightButton(_LC("MainMenu", "Repository"), btn_size, button_index++))
            {
                App::GetGuiManager()->RepositorySelector.SetVisible(true);
                this->SetVisible(false);
            }

            if (show_controls_entry && HighlightButton(_LC("MainMenu", "Controls"), btn_size, button_index++))
            {
                App::GetGuiManager()->GameControls.SetVisible(true);
                this->SetVisible(false);
            }

            if (HighlightButton(_L("Return to menu"), btn_size, button_index++))
            {
                App::GetGameContext()->PushMessage(Message(MSG_SIM_UNLOAD_TERRN_REQUESTED));
                if (App::mp_state->getEnum<MpState>() == MpState::CONNECTED)
                {
                    App::GetGameContext()->PushMessage(Message(MSG_NET_DISCONNECT_REQUESTED));
                }
                App::GetGameContext()->PushMessage(Message(MSG_GUI_OPEN_MENU_REQUESTED));
            }
        }

        if (HighlightButton(_LC("MainMenu", "Exit game"), btn_size, button_index))
        {
            App::GetGameContext()->PushMessage(Message(MSG_APP_SHUTDOWN_REQUESTED));
            this->SetVisible(false);
        }
    }

    if (App::app_state->getEnum<AppState>() == AppState::SIMULATION && App::mp_state->getEnum<MpState>() == MpState::CONNECTED)
    {
        // Prevent key presses from propagating to simulation.
        // Otherwise navigating menu with keys also moves/steers in game.
        // CAUTION: This queues the request! It becomes effective next frame.
        App::GetGuiManager()->RequestGuiCaptureKeyboard(true);

        // Before reading keys via IMGUI, make sure keyboard capturing is requested (not just queued).
        // Otherwise game event might already have been invoked and duplicate actions may happen.
        if (App::GetGuiManager()->IsGuiCaptureKeyboardRequested() &&
            ImGui::IsKeyPressed(ImGui::GetKeyIndex(ImGuiKey_Escape)))
        {
            this->SetVisible(false);
        }
    }

    if (!this->IsVisible())
    {
        cache_updated = false;
    }

    App::GetGuiManager()->RequestGuiCaptureKeyboard(ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows));
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
    m_kb_enter_index = -1;
}

void GameMainMenu::DrawVersionBox()
{
    const float margin = ImGui::GetIO().DisplaySize.y / 30.f;
    std::string game_ver   = fmt::format("{}: {}", _LC("MainMenu", "Game version"), ROR_VERSION_STRING);
    std::string rornet_ver = fmt::format("{}: {}", _LC("MainMenu", "Net. protocol"), RORNET_VERSION);
    float text_w = std::max(
        ImGui::CalcTextSize(game_ver.c_str()).x, ImGui::CalcTextSize(rornet_ver.c_str()).x);
    ImVec2 box_size(
        (2 * ImGui::GetStyle().WindowPadding.y) + text_w,
        (2 * ImGui::GetStyle().WindowPadding.y) + (2 * ImGui::GetTextLineHeight()));
    ImGui::SetNextWindowPos(ImGui::GetIO().DisplaySize - (box_size + ImVec2(margin, margin)));

    ImGui::PushStyleColor(ImGuiCol_WindowBg, WINDOW_BG_COLOR);
    ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoResize   | ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoInputs;
    if (ImGui::Begin(_LC("MainMenu", "Version box"), nullptr, flags))
    {
        ImGui::Text("%s", game_ver.c_str());
        ImGui::Text("%s", rornet_ver.c_str());
        ImGui::End();
    }
    ImGui::PopStyleColor(1);
}

void GameMainMenu::DrawNoticeBox()
{
    Ogre::TexturePtr tex = FetchIcon("accept.png");

    const float margin = ImGui::GetIO().DisplaySize.y / 30.f;
    std::string game_ver   = fmt::format("{}: {}", _LC("MainMenu", "Game version"), ROR_VERSION_STRING); // needed to align with VersionBox
    std::string rornet_ver = fmt::format("{}: {}", _LC("MainMenu", "Net. protocol"), RORNET_VERSION); // needed to align with VersionBox
    std::string cache_ntc = fmt::format("{}", _LC("MainMenu", "Cache updated"));
    float text_w = std::max(
        ImGui::CalcTextSize(game_ver.c_str()).x, ImGui::CalcTextSize(rornet_ver.c_str()).x);
    ImVec2 box_size(
        (2 * ImGui::GetStyle().WindowPadding.y) + text_w,
        (2 * ImGui::GetStyle().WindowPadding.y) + (4.5 * ImGui::GetTextLineHeight()));
    ImGui::SetNextWindowPos(ImGui::GetIO().DisplaySize - (box_size + ImVec2(margin, margin)));

    ImGui::PushStyleColor(ImGuiCol_WindowBg, WINDOW_BG_COLOR);
    ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoResize   | ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoInputs;
    if (ImGui::Begin(_LC("MainMenu", "Notice box"), nullptr, flags))
    {
        ImGui::Image(reinterpret_cast<ImTextureID>(tex->getHandle()), ImVec2(16, 16));
        ImGui::SameLine();
        ImGui::Text("%s", cache_ntc.c_str());
        ImGui::End();
    }
    ImGui::PopStyleColor(1);
}

bool GameMainMenu::HighlightButton(const std::string& txt,ImVec2 btn_size, int index) const{
    std::string button_txt = (m_kb_focus_index == index) ? fmt::format("--> {} <--", txt) : txt;
    return ImGui::Button(button_txt.c_str(), btn_size) || (m_kb_enter_index == index);
}

void GameMainMenu::HandleInputEvents()
{
    // Only handle keystrokes if keyboard capture is not requested or requested by us.
    bool kb_capture_req = App::GetGuiManager()->IsGuiCaptureKeyboardRequested();
    bool window_hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows);
    if (!kb_capture_req || window_hovered)
    {
        // Keyboard updates - move up/down and wrap on top/bottom. Initial index is '-1' which means "no focus"
        if (ImGui::IsKeyPressed(ImGui::GetKeyIndex(ImGuiKey_UpArrow)))
        {
            m_kb_focus_index = (m_kb_focus_index <= 0) ? (m_num_buttons - 1) : (m_kb_focus_index - 1);
        }
        if (ImGui::IsKeyPressed(ImGui::GetKeyIndex(ImGuiKey_DownArrow)))
        {
            m_kb_focus_index = (m_kb_focus_index < (m_num_buttons - 1)) ? (m_kb_focus_index + 1) : 0;
        }
        if (ImGui::IsKeyPressed(ImGui::GetKeyIndex(ImGuiKey_Enter)))
        {
            m_kb_enter_index = m_kb_focus_index;
        }
    }
}
