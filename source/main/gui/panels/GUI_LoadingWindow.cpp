/*
    This source file is part of Rigs of Rods
    Copyright 2005-2012 Pierre-Michel Ricordel
    Copyright 2007-2012 Thomas Fischer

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

#include "GUI_LoadingWindow.h"
#include <fmt/format.h>
#include <algorithm>

#include "Actor.h"
#include "GUIManager.h"
#include "GUIUtils.h"
#include "OgreImGui.h"
#include "Language.h"
#include "MobileUi.h"

using namespace RoR;
using namespace GUI;

void LoadingWindow::SetProgress(int percent, std::string const& text, bool render_frame/*=true*/)
{
    if (render_frame && m_timer.getMilliseconds() > 10)
    {
        App::GetGuiManager()->NewImGuiFrame(m_timer.getMilliseconds() * 0.001);
        m_timer.reset();
    }
    else
    {
        render_frame = false;
    }

    this->SetVisible(true); // Traditional behavior
    m_percent = percent;
    m_text = text;

    // Count lines
    Ogre::StringUtil::trim(m_text); // Remove leading/trailing whitespace, incl. newlines
    m_text_num_lines = 1; // First or single line
    size_t pos = 0;
    while ((pos = m_text.find("\n", pos+1)) != std::string::npos) // Count newlines
    {
        ++m_text_num_lines; // New line
    }

    if (render_frame)
    {
        this->Draw();
        Ogre::Root::getSingleton().renderOneFrame();
    }

    // Echo status to log
    Str<200> msg;
    msg << "[RoR|PleaseWaitUI] ";
    if      (percent == PERC_SHOW_SPINNER)     { msg << "<spinner>"; }
    else if (percent != PERC_HIDE_PROGRESSBAR) { msg << "<" << percent << "%>"; }
    msg << " " << text;
    RoR::Log(msg);
}

void LoadingWindow::SetProgressNetConnect(const std::string& net_status)
{
    this->SetProgress(PERC_SHOW_SPINNER,
                    fmt::format( "{} [{}:{}]\n{}", _LC("LoadingWindow", "Joining"),
                                App::mp_server_host->getStr(), App::mp_server_port->getInt(), net_status));
}

void LoadingWindow::Draw()
{
    if (MobileUi::IsEnabled())
    {
        // Design frame 7: full-frame flat backdrop, brand, eyebrow, stage line
        // with the percent right-aligned, and a 1000x16 bar at 300,400.
        using namespace MobileUi;
        const ImVec2 display = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(display);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::Begin("Please wait##mobile", nullptr,
                ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(ImVec2(0, 0), display, IM_COL32(6, 12, 15, 255));
        dl->AddRectFilled(ImVec2(0, 0), ImVec2(display.x * 0.62f, display.y * 0.55f), IM_COL32(12, 26, 32, 255));

        DrawBrandMark(dl, ImVec2(Cx(120.f), Cx(60.f)), Cx(36.f));
        TextTracked(dl, FontBody(), Cx(30.f), ImVec2(Cx(170.f), Cx(62.f)), Col::TEXT_HI, "TRUSSLINE", 0.14f);

        TextTracked(dl, FontMicro(), Cx(20.f), ImVec2(Cx(300.f), Cx(280.f)), Col::ACCENT_TEXT, "LOADING", 0.16f);
        dl->AddText(FontTitle(), Cx(44.f), ImVec2(Cx(298.f), Cx(312.f)), Col::TEXT_HI, m_text.c_str());

        const ImVec2 bar_mn(Cx(300.f), Cx(400.f));
        const ImVec2 bar_mx(bar_mn.x + Cx(1000.f), bar_mn.y + Cx(16.f));
        dl->AddRectFilled(bar_mn, bar_mx, Col::TRACK, Cx(8.f));
        dl->AddRect(bar_mn, bar_mx, Col::RIM_SOFT, Cx(8.f), 0, Cx(2.f));
        const int pct = std::max(0, std::min(m_percent, 100));
        if (m_percent >= 0 && pct > 0)
        {
            dl->AddRectFilled(bar_mn, ImVec2(bar_mn.x + (bar_mx.x - bar_mn.x) * (pct / 100.f), bar_mx.y),
                    Col::ACCENT, Cx(8.f));
        }
        if (m_percent >= 0)
        {
            const std::string pct_text = fmt::format("{}%", pct);
            dl->AddText(FontTitle(), Cx(34.f),
                    ImVec2(bar_mx.x - Cx(70.f), bar_mx.y + Cx(18.f)), Col::TEXT_HI, pct_text.c_str());
        }

        dl->AddLine(ImVec2(Cx(300.f), display.y - Cx(56.f)), ImVec2(Cx(1300.f), display.y - Cx(56.f)),
                Col::DIVIDER, Cx(2.f));
        dl->AddText(FontMicro(), Cx(22.f), ImVec2(Cx(300.f), display.y - Cx(42.f)), Col::TEXT_LO,
                "Tip: drag the steering and pedal groups from Settings > Mobile");

        ImGui::End();
        ImGui::PopStyleVar();
        return;
    }

    GUIManager::GuiTheme const& theme = App::GetGuiManager()->GetTheme();

    // Height calc
    float text_h = ImGui::CalcTextSize("A").y;
    float statusbar_h = text_h + (ImGui::GetStyle().FramePadding.y * 2);
    float titlebar_h = text_h + (ImGui::GetStyle().FramePadding.y * 2);

    float height = titlebar_h +
                   ImGui::GetStyle().WindowPadding.y +
                   (text_h * (m_text_num_lines + 1)) + // + One blank line
                   (ImGui::GetStyle().ItemSpacing.y * 2) + // Blank line, statusbar
                   statusbar_h +
                   ImGui::GetStyle().WindowPadding.y;

    ImGui::SetNextWindowSize(ImVec2(MobileUi::WindowSize(500.f, 0.f).x, height));
    ImGui::SetNextWindowPosCenter();
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove;
    ImGui::Begin(_LC("LoadingWindow", "Please wait"), nullptr, flags);
    ImGui::Text("%s", m_text.c_str());
    
    if (m_percent == PERC_SHOW_SPINNER)
    {
        float spinner_size = 8.f;
        LoadingIndicatorCircle("spinner", spinner_size, theme.value_blue_text_color, theme.value_blue_text_color, 10, 10);
    }
    else if (m_percent == PERC_HIDE_PROGRESSBAR)
    {
        ImGui::NewLine();
    }
    else
    {
        ImGui::NewLine();
        ImGui::ProgressBar(static_cast<float>(m_percent)/100.f);
    }
    ImGui::End();
}
