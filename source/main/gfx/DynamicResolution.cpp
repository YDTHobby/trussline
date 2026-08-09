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

#include "DynamicResolution.h"

#include "Application.h"
#include "CVar.h"

#ifdef __ANDROID__
#    include "AndroidMain.h"
#endif

#include <algorithm>

using namespace RoR;

const float DynamicResolution::STEPS[DynamicResolution::NUM_STEPS] =
    { 1.00f, 0.95f, 0.90f, 0.85f, 0.80f, 0.75f, 0.70f, 0.60f, 0.50f };

void DynamicResolution::Reset()
{
    m_step = 0;
    m_scale = 1.f;
    m_smoothed_ms = 0.f;
    m_hold_s = 0.f;
#ifdef __ANDROID__
    RoR::AndroidSetRenderScale(1.f);
#endif
}

void DynamicResolution::Update(float frame_time_ms, bool unpaced_cost)
{
#ifdef __ANDROID__
    const bool enabled = App::gfx_dynamic_resolution != nullptr &&
                         App::gfx_dynamic_resolution->getBool();

    if (!enabled)
    {
        // Only act on the transition, so a player who never turns this on never
        // pays a surface resize for it.
        if (m_was_enabled)
        {
            this->Reset();
            m_was_enabled = false;
        }
        return;
    }
    m_was_enabled = true;

    if (frame_time_ms <= 0.f || frame_time_ms > 1000.f)
        return; // Load hitch or a stalled frame; not a signal about resolution.

    // The target is the frame budget the pacer is already aiming at. Note
    // `gfx_fps_limit` 0 means "unlimited" in the UI but resolves to a 30 fps
    // budget inside `TrusslineSwappySetTargetFps`, so 30 is the honest default
    // to match here rather than something faster that can never be met.
    int target_fps = App::gfx_fps_limit != nullptr ? App::gfx_fps_limit->getInt() : 0;
    if (target_fps < 20 || target_fps > 120)
        target_fps = 30;
    const float target_ms = 1000.f / static_cast<float>(target_fps);

    // ~0.5 s of memory at 30 fps. Long enough to ignore a single slow frame,
    // short enough to react before the player reads it as a stall.
    const float alpha = 0.06f;
    m_smoothed_ms = (m_smoothed_ms <= 0.f)
        ? frame_time_ms
        : m_smoothed_ms + alpha * (frame_time_ms - m_smoothed_ms);

    if (m_hold_s > 0.f)
    {
        m_hold_s -= frame_time_ms * 0.001f;
        return;
    }

    const float floor_scale = App::gfx_dynamic_resolution_min != nullptr
        ? App::gfx_dynamic_resolution_min->getFloat() : 0.5f;

    int lowest_allowed = NUM_STEPS - 1;
    while (lowest_allowed > 0 && STEPS[lowest_allowed] < floor_scale - 0.001f)
        --lowest_allowed;

    const int previous = m_step;

    // An unpaced Swappy cost can prove real headroom even while presentation is
    // locked at 30 fps. The reference Mali needs roughly one quarter of the
    // budget free to feed its tiled/present pipeline without falling onto the
    // next refresh; a 10% GPU reserve still delivered only 23-28 visible fps.
    // Wall time is only a fallback:
    // under pacing it cannot distinguish 20 ms of work from 32 ms of work, so it
    // retains the older miss/recovery thresholds rather than scaling forever.
    const float down_threshold = target_ms * (unpaced_cost ? 0.75f : 1.05f);
    // Recovery requires substantial, sustained GPU headroom. At 0.72 the
    // reference phone's 0.80 and 0.85 steps straddled the threshold and
    // recreated the swapchain every few seconds. 0.65 preserves hysteresis
    // across clock noise while still restoring resolution after a cheap scene.
    const float up_threshold   = target_ms * (unpaced_cost ? 0.60f : 0.80f);
    if (m_smoothed_ms > down_threshold && m_step < lowest_allowed)
    {
        ++m_step;
    }
    else if (m_smoothed_ms < up_threshold && m_step > 0)
    {
        --m_step;
    }

    if (m_step != previous)
    {
        m_scale = STEPS[m_step];
        RoR::AndroidSetRenderScale(m_scale);
        // Two seconds before the next change: a swapchain recreation costs a
        // frame, and the smoothed average needs time to reflect the new size
        // before it is worth trusting again.
        m_hold_s = 2.f;
        m_smoothed_ms = target_ms; // Neutral restart, not the pre-change value.
    }
#else
    (void)frame_time_ms;
#endif
}
