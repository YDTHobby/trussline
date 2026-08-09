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

/// @file
/// @brief Dynamic resolution scaling driven by measured frame time (ROADMAP 6.4).

#pragma once

namespace RoR {

/// Picks a render scale from frame time and applies it to the Android surface.
///
/// **Why this is worth building, and why it was not before.** ROADMAP 6.4
/// deferred DRS because the conventional implementation - render the scene into
/// an offscreen target and blit it back up - is the extra full-screen bandwidth
/// pass § 6.1 forbids on a tiler, and nothing established that resolution was
/// the constraint in the first place. Both halves of that objection are now
/// answered:
///
///  - V-157 measured it. A three-point resolution sweep on the reference device,
///    with geometry held constant at 88 batches, fits
///    `frame_ms = 26.2 + 35.95 * Mpx` with ±0.04 ms residuals. **61% of the
///    frame is pixel-proportional at native.** Resolution is the constraint.
///
///  - There is no blit. `AndroidSetRenderScale` resizes the *surface buffer*
///    and the display controller scales it to the panel during composition,
///    which it does anyway. No offscreen target, no read-back, no extra pass.
///
/// The controller is deliberately dull: a smoothed frame time, a small ladder of
/// scales, and enough hysteresis that it settles instead of pumping. Oscillating
/// resolution is far more objectionable than a steady lower one.
class DynamicResolution
{
public:
    /// Feed one frame. When `unpaced_cost` is true, `frame_time_ms` excludes the
    /// present wait (Swappy CPU/GPU tracer) and the controller keeps explicit
    /// headroom below the visible frame budget. The fallback wall interval can
    /// recover a missed target but cannot prove headroom under a frame cap.
    void Update(float frame_time_ms, bool unpaced_cost);

    /// Current scale, 1.0 when inactive. Diagnostics only.
    float GetScale() const { return m_scale; }

    /// Drop back to native and forget the history - used when the feature is
    /// switched off so the player is not left at a reduced resolution.
    void Reset();

private:
    /// Ladder rather than a continuous value: each step is a swapchain
    /// recreation, so the set of reachable sizes should be small and repeatable.
    static const int   NUM_STEPS = 9;
    static const float STEPS[NUM_STEPS];

    int   m_step = 0;             //!< Index into STEPS; 0 is native.
    float m_scale = 1.f;
    float m_smoothed_ms = 0.f;    //!< Exponential moving average.
    float m_hold_s = 0.f;         //!< Debounce timer; no change while positive.
    bool  m_was_enabled = false;
};

} // namespace RoR
