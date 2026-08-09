/*
    This source file is part of Trussline

    Trussline is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.
*/

/// @file
/// @brief Quality auto-step-down driven by the platform thermal status (ROADMAP 6.4).
///
/// The device tells us when it is thermally constrained; sustained performance
/// is the stated target (guiding principle 7), so the honest response is to
/// spend less rather than to keep missing the frame budget. This governor owns
/// only *reversible, frame-local* settings - sight range, reflections,
/// particles and the pacing target. It deliberately does not touch anything
/// that needs a terrain reload (shadows, vegetation), because silently
/// reloading the world mid-drive is worse than the heat.
///
/// The user's own choices are respected: whatever the settings were when the
/// device was cool is what gets restored, and a user change while throttled
/// becomes the new baseline rather than being reverted.

#pragma once

namespace RoR {

/// True while the governor is holding reflections off for heat.
///
/// The governor used to express this by writing `gfx_envmap_enabled` directly,
/// which had a side effect nobody wanted: that CVar is one of the values
/// `DetectGfxQualityPreset` compares, so throttling silently flipped the
/// settings screen to "Custom - individual settings differ from every preset"
/// while the user had changed nothing. Suppression is a *runtime* state, not a
/// preference, so it lives here and the preference is left alone.
bool IsThermalEnvmapSuppressed();

/// Set by the governor as it steps. Not for UI code - the player's preference
/// is `gfx_envmap_enabled` and this must not overwrite it.
void SetThermalEnvmapSuppressed(bool suppressed);

class ThermalGovernor
{
public:
    /// Call once per rendered frame with the frame delta in seconds. No-op on
    /// desktop and on devices whose runtime never provided a thermal manager.
    void Update(float dt);

    /// Severity currently applied, 0 when unthrottled. For the perf overlay.
    int GetAppliedStep() const { return m_applied_step; }

private:
    void CaptureBaseline();
    void ApplyStep(int step);

    bool     m_baseline_valid = false;
    int      m_applied_step = 0;
    int      m_pending_step = 0;
    float    m_pending_seconds = 0.f;
    unsigned m_seen_preset_generation = 0; //!< Re-capture when a preset is applied under throttle.

    // Baseline (user-chosen) values, restored as the device cools. Reflections
    // are not here: they are suppressed at runtime rather than overwritten, so
    // there is nothing to restore. Sight range is not here either - it is only
    // read while a terrain loads, so writing it mid-session did nothing at all.
    int m_baseline_particles = 0;
    int m_baseline_fps_limit = 0;
};

} // namespace RoR
