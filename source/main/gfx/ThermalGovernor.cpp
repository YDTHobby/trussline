/*
    This source file is part of Trussline

    Trussline is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.
*/

#include "ThermalGovernor.h"

#include "Application.h"
#include "AppContext.h"
#include "CVar.h"
#include "GfxQuality.h"

#include <atomic>

#ifdef __ANDROID__
#    include "AndroidFramePacing.h"
#    include "AndroidPerformanceHints.h"
#    include <android/log.h>
#endif

#include <algorithm>

namespace RoR {

#ifdef __ANDROID__

namespace {

// Hold a level for this long before acting. Thermal status flaps around a
// boundary; reacting instantly would visibly pump quality up and down.
const float STEP_DEBOUNCE_SECONDS = 5.f;

int StepForLevel(AndroidThermalLevel level)
{
    switch (level)
    {
    case AndroidThermalLevel::NONE:
    case AndroidThermalLevel::LIGHT:
    case AndroidThermalLevel::UNKNOWN:
        return 0;
    case AndroidThermalLevel::MODERATE:
        return 1;
    case AndroidThermalLevel::SEVERE:
        return 2;
    default:
        // CRITICAL and worse: the platform is about to take much blunter
        // action than we can. Spend as little as possible.
        return 3;
    }
}

/// Runtime suppression, not a preference - see the header. Atomic because the
/// governor writes it on the render thread while the envmap update reads it.
std::atomic<bool> g_envmap_suppressed{false};

} // namespace

void SetThermalEnvmapSuppressed(bool suppressed)
{
    g_envmap_suppressed.store(suppressed, std::memory_order_relaxed);
}

void ThermalGovernor::CaptureBaseline()
{
    m_baseline_particles = App::gfx_particles_mode->getInt();
    m_baseline_fps_limit = App::gfx_fps_limit->getInt();
    m_baseline_valid = true;
}

void ThermalGovernor::ApplyStep(int step)
{
    if (!m_baseline_valid)
    {
        return;
    }

    // Every step is expressed relative to the captured baseline, so stepping
    // back down restores exactly what the user had rather than a guess.
    //
    // Sight range used to be step 1's headline lever and it never did anything:
    // `gfx_sight_range` is read by `Terrain::initCamera` while a terrain loads
    // and by `MeshObject` as it creates entities - there is no per-frame reader
    // anywhere - so writing it mid-session changed no pixel while the log line
    // below claimed a reduction. A lever that only exists in the log is worse
    // than no lever, so it is gone rather than "kept for later".
    switch (step)
    {
    case 0:
        SetThermalEnvmapSuppressed(false);
        App::gfx_particles_mode->setVal(m_baseline_particles);
        App::gfx_fps_limit->setVal(m_baseline_fps_limit);
        break;
    case 1:
        // Cheapest meaningful saving: stop re-rendering the reflection cubemap.
        SetThermalEnvmapSuppressed(true);
        App::gfx_particles_mode->setVal(m_baseline_particles);
        App::gfx_fps_limit->setVal(m_baseline_fps_limit);
        break;
    case 2:
        SetThermalEnvmapSuppressed(true);
        App::gfx_particles_mode->setVal(0);
        App::gfx_fps_limit->setVal(m_baseline_fps_limit);
        break;
    default:
        SetThermalEnvmapSuppressed(true);
        App::gfx_particles_mode->setVal(0);
        // Halving the pacing target is the largest lever available without a
        // reload; Swappy honours the new interval on the next frame.
        App::gfx_fps_limit->setVal(20);
        break;
    }

    __android_log_print(ANDROID_LOG_INFO, "Trussline/Thermal",
            "quality step %d applied: envmap_suppressed=%d particles=%d fps_limit=%d",
            step, IsThermalEnvmapSuppressed() ? 1 : 0,
            App::gfx_particles_mode->getInt(), App::gfx_fps_limit->getInt());
}

void ThermalGovernor::Update(float dt)
{
    // Unconditional: the pacer must track the effective frame-rate target even
    // when the governor itself is switched off, because the user's own
    // battery-saver toggle writes the same CVar.
    TrusslineSwappySetTargetFps(App::gfx_fps_limit->getInt());

    if (App::gfx_thermal_governor == nullptr || !App::gfx_thermal_governor->getBool())
    {
        if (m_applied_step != 0)
        {
            ApplyStep(0); // Turned off mid-throttle: hand the settings back.
            m_applied_step = 0;
        }
        return;
    }

    AndroidThermalLevel level = AndroidGetThermalLevel();

    // Zero-default diagnostic override so the step logic can be exercised
    // without waiting for real heat. Shipping configs leave this at 0.
    const int forced = App::diag_thermal_force_level != nullptr
        ? App::diag_thermal_force_level->getInt() : 0;
    if (forced > 0 && forced <= static_cast<int>(AndroidThermalLevel::SHUTDOWN))
    {
        level = static_cast<AndroidThermalLevel>(forced);
    }

    if (level == AndroidThermalLevel::UNKNOWN)
    {
        return; // No thermal service on this runtime; make no claims.
    }

    if (!m_baseline_valid)
    {
        CaptureBaseline();
    }
    else if (m_applied_step == 0)
    {
        // Unthrottled: keep tracking the user's current choices as the baseline.
        CaptureBaseline();
    }
    else if (GfxPresetGeneration() != m_seen_preset_generation)
    {
        // Throttled, and the player just picked a different quality preset. The
        // baseline is only re-read while unthrottled, so without this the
        // governor would hand back the settings from *before* their choice as
        // the device cooled - silently undoing it minutes later, which reads as
        // the game overriding the player.
        CaptureBaseline();
        ApplyStep(m_applied_step); // Re-apply the current step over the new baseline.
    }
    m_seen_preset_generation = GfxPresetGeneration();

    const int wanted = StepForLevel(level);
    if (wanted == m_applied_step)
    {
        m_pending_step = wanted;
        m_pending_seconds = 0.f;
        return;
    }

    if (wanted != m_pending_step)
    {
        m_pending_step = wanted;
        m_pending_seconds = 0.f;
        return;
    }

    m_pending_seconds += dt;

    if (m_pending_seconds >= STEP_DEBOUNCE_SECONDS)
    {
        ApplyStep(wanted);
        m_applied_step = wanted;
        m_pending_seconds = 0.f;
    }
}

#else // !__ANDROID__

void ThermalGovernor::CaptureBaseline() {}
void ThermalGovernor::ApplyStep(int) {}
void ThermalGovernor::Update(float /*dt*/) {}
void SetThermalEnvmapSuppressed(bool) {}

#endif // __ANDROID__

bool IsThermalEnvmapSuppressed()
{
#ifdef __ANDROID__
    return g_envmap_suppressed.load(std::memory_order_relaxed);
#else
    return false;
#endif
}

} // namespace RoR
