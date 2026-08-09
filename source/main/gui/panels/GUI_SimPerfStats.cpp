/*
    This source file is part of Rigs of Rods
    Copyright 2005-2012 Pierre-Michel Ricordel
    Copyright 2007-2012 Thomas Fischer
    Copyright 2013-2019 Petr Ohlidal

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

#include "GUI_SimPerfStats.h"

#include "Actor.h"
#include "AppContext.h"
#include "GUIManager.h"
#include "Language.h"
#include <algorithm>
#include <iomanip>
#include <vector>

#include <imgui.h>
#include <Ogre.h>

using namespace RoR;
using namespace GUI;

namespace {
const float TARGET_FRAME_TIME_MS = 33.333333f;
const float FRAME_GRAPH_MAX_MS = TARGET_FRAME_TIME_MS * 2.0f;
}

void SimPerfStats::SetVisible(bool vis)
{
    if (vis && !m_is_visible)
    {
        m_frame_times_ms.fill(0.0f);
        m_frame_time_count = 0u;
        m_frame_time_next = 0u;
    }
    m_is_visible = vis;
}

void SimPerfStats::Draw()
{
    GUIManager::GuiTheme const& theme = App::GetGuiManager()->GetTheme();

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar;
    ImGui::SetNextWindowPos(theme.screen_edge_padding);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, theme.semitransparent_window_bg);
    ImVec2 histogram_size = ImVec2(60.f, 35.f);
    ImGui::Begin("FPS", &m_is_visible, flags);

    const Ogre::RenderTarget::FrameStats& stats = App::GetAppContext()->GetRenderWindow()->getStatistics();

    const float frame_time_ms = ImGui::GetIO().DeltaTime * 1000.0f;
    m_frame_times_ms[m_frame_time_next] = frame_time_ms;
    m_frame_time_next = (m_frame_time_next + 1u) % FRAME_TIME_SAMPLE_COUNT;
    m_frame_time_count = std::min(m_frame_time_count + 1u, FRAME_TIME_SAMPLE_COUNT);

    std::string title = fmt::format("FPS: {:5.1f}, Batch: {:5}, Tri: {:6}", stats.lastFPS, stats.batchCount, stats.triangleCount);
    ImGui::SetCursorPosX((ImGui::GetWindowSize().x - ImGui::CalcTextSize(title.c_str()).x) * 0.5f);
    ImGui::Text("%s", title.c_str());

    ImGui::Separator();

    std::string a = "Current";
    ImGui::SetCursorPosX((histogram_size.x + (3 * ImGui::GetStyle().ItemSpacing.x) + ImGui::GetStyle().FramePadding.x - ImGui::CalcTextSize(a.c_str()).x) * 0.5f);
    ImGui::Text("%s", _LC("SimPerfStats", a.c_str()));
    ImGui::SameLine();

    std::string b = "Average";
    ImGui::SetCursorPosX((histogram_size.x * 3 + (5 * ImGui::GetStyle().ItemSpacing.x) + ImGui::GetStyle().FramePadding.x - ImGui::CalcTextSize(b.c_str()).x) * 0.5f);
    ImGui::Text("%s", _LC("SimPerfStats", b.c_str()));
    ImGui::SameLine();

    std::string c = "Worst";
    ImGui::SetCursorPosX((histogram_size.x * 5 + (7 * ImGui::GetStyle().ItemSpacing.x) + ImGui::GetStyle().FramePadding.x - ImGui::CalcTextSize(c.c_str()).x) * 0.5f);
    ImGui::Text("%s", _LC("SimPerfStats", c.c_str()));
    ImGui::SameLine();

    std::string d = "Best";
    ImGui::SetCursorPosX((histogram_size.x * 7 + (9 * ImGui::GetStyle().ItemSpacing.x) + ImGui::GetStyle().FramePadding.x - ImGui::CalcTextSize(d.c_str()).x) * 0.5f);
    ImGui::Text("%s", _LC("SimPerfStats", d.c_str()));

    ImGui::PlotHistogram("", &stats.lastFPS, 1, 0, this->Convert(stats.lastFPS).c_str(), 0.f, stats.bestFPS, histogram_size);
    ImGui::SameLine();
    ImGui::PlotHistogram("", &stats.avgFPS, 1, 0, this->Convert(stats.avgFPS).c_str(), 0.f, stats.bestFPS, histogram_size);
    ImGui::SameLine();
    ImGui::PlotHistogram("", &stats.worstFPS, 1, 0, this->Convert(stats.worstFPS).c_str(), 0.f, stats.bestFPS, histogram_size);
    ImGui::SameLine();
    ImGui::PlotHistogram("", &stats.bestFPS, 1, 0, this->Convert(stats.bestFPS).c_str(), 0.f, stats.bestFPS, histogram_size);

    std::vector<float> ordered_frame_times;
    ordered_frame_times.reserve(m_frame_time_count);
    float frame_time_sum = 0.0f;
    float frame_time_max = 0.0f;
    size_t frames_over_budget = 0u;
    for (size_t i = 0u; i < m_frame_time_count; ++i)
    {
        const float sample = m_frame_times_ms[i];
        ordered_frame_times.push_back(sample);
        frame_time_sum += sample;
        frame_time_max = std::max(frame_time_max, sample);
        frames_over_budget += sample > TARGET_FRAME_TIME_MS ? 1u : 0u;
    }
    std::sort(ordered_frame_times.begin(), ordered_frame_times.end());
    const float frame_time_average = m_frame_time_count > 0u ?
        frame_time_sum / static_cast<float>(m_frame_time_count) : 0.0f;
    const size_t p95_index = m_frame_time_count > 0u ?
        static_cast<size_t>((m_frame_time_count - 1u) * 0.95f) : 0u;
    const float frame_time_p95 = m_frame_time_count > 0u ? ordered_frame_times[p95_index] : 0.0f;
    const float over_budget_percent = m_frame_time_count > 0u ?
        100.0f * static_cast<float>(frames_over_budget) / static_cast<float>(m_frame_time_count) : 0.0f;

    ImGui::Separator();
    ImGui::Text("Frame time: %5.2f ms  avg %5.2f  p95 %5.2f  max %5.2f",
        frame_time_ms, frame_time_average, frame_time_p95, frame_time_max);
    ImGui::Text("30 fps budget: %.2f ms  over budget: %.1f%% (%zu/%zu)",
        TARGET_FRAME_TIME_MS, over_budget_percent, frames_over_budget, m_frame_time_count);
    const int plot_offset = m_frame_time_count == FRAME_TIME_SAMPLE_COUNT ?
        static_cast<int>(m_frame_time_next) : 0;
    ImGui::PlotLines("##FrameTimeHistory", m_frame_times_ms.data(),
        static_cast<int>(m_frame_time_count), plot_offset, nullptr, 0.0f,
        FRAME_GRAPH_MAX_MS, ImVec2(360.0f, 80.0f));
    const ImVec2 graph_min = ImGui::GetItemRectMin();
    const ImVec2 graph_max = ImGui::GetItemRectMax();
    const float target_y = graph_max.y -
        (TARGET_FRAME_TIME_MS / FRAME_GRAPH_MAX_MS) * (graph_max.y - graph_min.y);
    ImGui::GetWindowDrawList()->AddLine(
        ImVec2(graph_min.x, target_y), ImVec2(graph_max.x, target_y),
        IM_COL32(255, 190, 64, 220), 1.0f);

    ImGui::End();
    ImGui::PopStyleColor(1); // WindowBg
}

std::string SimPerfStats::Convert(const float f)
{
    std::stringstream s;
    s << std::fixed << std::setprecision(2) << f;
    return s.str();
}
