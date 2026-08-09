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

#include "GfxQuality.h"

#include "Application.h"
#include "CVar.h"

#include <string>

#ifdef __ANDROID__
#    include <unistd.h>
#endif

using namespace RoR;

namespace {

/// One row of the preset table. Everything that is allowed to vary between the
/// three shipping tiers is here. The Android UI deliberately exposes no
/// per-setting overrides; individual CVars remain available to diagnostic
/// configs and the console so measurements do not lose their controls.
struct PresetRow
{
    GfxShadowType shadow_type;
    int           shadow_cascades;   //!< Only meaningful when shadows are on.
    bool          envmap;
    int           envmap_rate;
    int           envmap_interval;
    GfxVegetation vegetation;
    int           sight_range;
    GfxTexFilter  texture_filter;
    int           anisotropy;
    int           particles;
    int           particle_budget;
    int           skidmarks;
    int           skidmark_length;
    int           skidmark_segments;
    bool          videocams;
    int           videocam_fps;
    float         videocam_scale;
    int           surveymap_resolution;
    bool          tonemap;
};

/// The table. Costs against the reference device (Redmi, Mali-G52, 1600x720,
/// sustained clocks - V-157/V-160):
///
///  - Shadows, 2 cascades + PCF 2x2: ~19 ms/frame. One cascade halves both the
///    caster pass and the receiver sampling loop, which is the only cheap
///    middle rung available - `gfx_shadow_quality` is inert on Android (every
///    split clamps to 1024) and OGRE's PCF filter has no single-tap option.
///  - The reflection cubemap: ~12 ms/frame. V-164 corrected V-160's first
///    attribution: the shipped Daf's chrome beams really do sample it. It is
///    therefore a real visual/cost trade, kept HIGH-only rather than described
///    as dead work.
///  - LOW now has 30 fps headroom at native resolution on the reference device
///    after correcting Vulkan swap-image fence ownership (V-174). DRS remains
///    diagnostic-only until the reference device can upscale the smaller
///    SurfaceView buffer without clipping the world and touch HUD (V-176).
const PresetRow PRESETS[3] = {
    // LOW - the measured entry tier.
    { GfxShadowType::NONE, 1, false, 1, 1, GfxVegetation::NONE,    1000,
      GfxTexFilter::BILINEAR,    1, 1, 25, 1, 100, 4, true, 8, 0.50f, 1024, false },
    // MEDIUM - shadows return at one cascade.
    { GfxShadowType::PSSM, 1, false, 1, 1, GfxVegetation::x20PERC, 2000,
      GfxTexFilter::TRILINEAR,   1, 1, 50, 1, 200, 10, true, 15, 0.75f, 1024, true },
    // HIGH - the full feature set. V-179 keeps full-size live cameras and
    // dynamic reflections, but budgets their refresh cadence: 20 Hz cameras
    // and one cubemap face every two frames reduced the Redmi frame p99 from
    // 64.102 to 54.815 ms without deleting either feature.
    { GfxShadowType::PSSM, 2, true,  1, 2, GfxVegetation::x50PERC, 3500,
      GfxTexFilter::ANISOTROPIC, 4, 1, 100, 1, 300, 20, true, 20, 1.00f, 2048, true },
};

const char* NAMES[3] = { "LOW", "MEDIUM", "HIGH" };

unsigned g_preset_generation = 0;

} // namespace

const char* const* RoR::GfxQualityNames()
{
    return NAMES;
}

void RoR::ApplyGfxQualityPreset(GfxQualityLevel level)
{
    const int idx = static_cast<int>(level);
    if (idx < 0 || idx > 2)
        return;
    const PresetRow& row = PRESETS[idx];

    App::gfx_shadow_type->setVal(static_cast<int>(row.shadow_type));
    App::gfx_shadow_cascades->setVal(row.shadow_cascades);
    App::gfx_envmap_enabled->setVal(row.envmap);
    App::gfx_envmap_rate->setVal(row.envmap_rate);
    App::gfx_envmap_interval->setVal(row.envmap_interval);
    App::gfx_vegetation_mode->setVal(static_cast<int>(row.vegetation));
    App::gfx_sight_range->setVal(row.sight_range);
    App::gfx_texture_filter->setVal(static_cast<int>(row.texture_filter));
    App::gfx_anisotropy->setVal(row.anisotropy);
    App::gfx_particles_mode->setVal(row.particles);
    App::gfx_particle_budget->setVal(row.particle_budget);
    App::gfx_skidmarks_mode->setVal(row.skidmarks);
    App::gfx_skidmark_length->setVal(row.skidmark_length);
    App::gfx_skidmark_segments->setVal(row.skidmark_segments);
    App::gfx_enable_videocams->setVal(row.videocams);
    App::gfx_videocam_fps->setVal(row.videocam_fps);
    App::gfx_videocam_scale->setVal(row.videocam_scale);
    App::gfx_surveymap_resolution->setVal(row.surveymap_resolution);

    // Tier-invariant policy is asserted too. This makes choosing a preset
    // converge from any old/custom config instead of retaining expensive or
    // obsolete leftovers that the three-button UI can no longer display.
    App::gfx_flares_mode->setVal(static_cast<int>(GfxFlaresMode::ALL_VEHICLES_ALL_LIGHTS));
    App::gfx_sky_mode->setVal(static_cast<int>(GfxSkyMode::TRUSSLINE));
    App::gfx_water_mode->setVal(static_cast<int>(GfxWaterMode::TRUSSLINE));
    App::gfx_reduce_shadows->setVal(true);
    App::gfx_shadow_quality->setVal(2); // Android size is clamped; cascades are the lever.
    App::gfx_auto_lod->setVal(true);
    App::gfx_alt_actor_materials->setVal(false);
    App::gfx_envmap_lazy->setVal(true);
    App::gfx_sort_front_to_back->setVal(false); // V-146: no gain in the reference scene.
    App::gfx_sky_late->setVal(false);           // V-162: no gain on Mali FPK.
    App::gfx_tonemap->setVal(row.tonemap);       // V-177: LOW saves ~8 ms GPU with it off.
    App::gfx_bloom->setVal(false);               // Cost remains unproven in a GPU-bound scene.
    App::gfx_fps_limit->setVal(30);
#ifdef __ANDROID__
    App::gfx_thermal_governor->setVal(true);
    App::gfx_dynamic_resolution->setVal(false);
    App::gfx_dynamic_resolution_min->setVal(0.80f);
    App::gfx_window_videocams->setVal(false);
    // The main viewport refreshes PSSM once per frame. Tiny mirror/camera and
    // reflection RTTs reuse those maps rather than rebuilding every cascade
    // for every auxiliary view; shadow reception remains enabled.
    App::gfx_auxiliary_shadow_updates->setVal(false);
#else
    App::gfx_auxiliary_shadow_updates->setVal(true);
#endif

    ++g_preset_generation;
    RoR::LogFormat("[RoR|Gfx] Quality preset applied: %s", NAMES[idx]);
}

unsigned RoR::GfxPresetGeneration()
{
    return g_preset_generation;
}

GfxQualityLevel RoR::DetectGfxQualityPreset()
{
#ifdef __ANDROID__
    const bool android_policy = App::gfx_thermal_governor->getBool() &&
        !App::gfx_dynamic_resolution->getBool() &&
        App::gfx_dynamic_resolution_min->getFloat() == 0.80f &&
        !App::gfx_window_videocams->getBool() &&
        !App::gfx_auxiliary_shadow_updates->getBool();
#else
    const bool android_policy = App::gfx_auxiliary_shadow_updates->getBool();
#endif
    for (int i = 0; i < 3; ++i)
    {
        const PresetRow& row = PRESETS[i];
        if (App::gfx_shadow_type->getEnum<GfxShadowType>() == row.shadow_type &&
            (row.shadow_type == GfxShadowType::NONE ||
                App::gfx_shadow_cascades->getInt() == row.shadow_cascades) &&
            App::gfx_envmap_enabled->getBool() == row.envmap &&
            App::gfx_envmap_rate->getInt() == row.envmap_rate &&
            App::gfx_envmap_interval->getInt() == row.envmap_interval &&
            App::gfx_vegetation_mode->getEnum<GfxVegetation>() == row.vegetation &&
            App::gfx_sight_range->getInt() == row.sight_range &&
            App::gfx_texture_filter->getEnum<GfxTexFilter>() == row.texture_filter &&
            App::gfx_anisotropy->getInt() == row.anisotropy &&
            App::gfx_particles_mode->getInt() == row.particles &&
            App::gfx_particle_budget->getInt() == row.particle_budget &&
            App::gfx_skidmarks_mode->getInt() == row.skidmarks &&
            App::gfx_skidmark_length->getInt() == row.skidmark_length &&
            App::gfx_skidmark_segments->getInt() == row.skidmark_segments &&
            App::gfx_enable_videocams->getBool() == row.videocams &&
            App::gfx_videocam_fps->getInt() == row.videocam_fps &&
            App::gfx_videocam_scale->getFloat() == row.videocam_scale &&
            App::gfx_surveymap_resolution->getInt() == row.surveymap_resolution &&
            App::gfx_flares_mode->getEnum<GfxFlaresMode>() == GfxFlaresMode::ALL_VEHICLES_ALL_LIGHTS &&
            App::gfx_sky_mode->getEnum<GfxSkyMode>() == GfxSkyMode::TRUSSLINE &&
            App::gfx_water_mode->getEnum<GfxWaterMode>() == GfxWaterMode::TRUSSLINE &&
            App::gfx_reduce_shadows->getBool() &&
            App::gfx_auto_lod->getBool() &&
            !App::gfx_alt_actor_materials->getBool() &&
            App::gfx_envmap_lazy->getBool() &&
            !App::gfx_sort_front_to_back->getBool() &&
            !App::gfx_sky_late->getBool() &&
            App::gfx_tonemap->getBool() == row.tonemap &&
            !App::gfx_bloom->getBool() &&
            App::gfx_fps_limit->getInt() == 30 &&
            android_policy)
        {
            return static_cast<GfxQualityLevel>(i);
        }
    }
    return GfxQualityLevel::CUSTOM;
}

namespace {

/// What the running process consumed, per scope. Snapshot rather than "dirty
/// flag set by the UI": a flag has to be wired into every write site (two
/// preset rows, the individual GameSettings combos, the console) and silently
/// misses whichever one is added next.
struct ApplySnapshot
{
    bool valid = false;
    // Startup scope.
    int  shadow_type = 0;
    int  texture_filter = 0;
    int  anisotropy = 0;
    bool tonemap = false;
    // Terrain scope.
    int  shadow_cascades = 0;
    int  vegetation = 0;
    int  sight_range = 0;
    int  particles = 0;
    int  particle_budget = 0;
    int  skidmark_length = 0;
    int  skidmark_segments = 0;
    int  videocams = 0;
    float videocam_scale = 1.f;
    int  surveymap_resolution = 0;
};

ApplySnapshot g_startup_snapshot;
ApplySnapshot g_terrain_snapshot;
std::string   g_pending_detail;

void AppendDetail(std::string& out, const char* what)
{
    if (!out.empty())
        out += ", ";
    out += what;
}

} // namespace

void RoR::SnapshotGfxApplyState(GfxApplyScope scope)
{
    if (scope == GfxApplyScope::STARTUP)
    {
        g_startup_snapshot.shadow_type    = App::gfx_shadow_type->getInt();
        g_startup_snapshot.texture_filter = App::gfx_texture_filter->getInt();
        g_startup_snapshot.anisotropy     = App::gfx_anisotropy->getInt();
        g_startup_snapshot.tonemap        = App::gfx_tonemap->getBool();
        g_startup_snapshot.valid = true;
    }
    else
    {
        g_terrain_snapshot.shadow_cascades = App::gfx_shadow_cascades->getInt();
        g_terrain_snapshot.vegetation      = App::gfx_vegetation_mode->getInt();
        g_terrain_snapshot.sight_range     = App::gfx_sight_range->getInt();
        g_terrain_snapshot.particles       = App::gfx_particles_mode->getInt();
        g_terrain_snapshot.particle_budget = App::gfx_particle_budget->getInt();
        g_terrain_snapshot.skidmark_length = App::gfx_skidmark_length->getInt();
        g_terrain_snapshot.skidmark_segments = App::gfx_skidmark_segments->getInt();
        g_terrain_snapshot.videocams       = App::gfx_enable_videocams->getInt();
        g_terrain_snapshot.videocam_scale  = App::gfx_videocam_scale->getFloat();
        g_terrain_snapshot.surveymap_resolution = App::gfx_surveymap_resolution->getInt();
        g_terrain_snapshot.valid = true;
    }
}

RoR::GfxApplyNeed RoR::GfxPendingApply()
{
    g_pending_detail.clear();
    GfxApplyNeed need = GfxApplyNeed::NONE;

    // Restart-bound first, because it subsumes the reload case. All four are
    // read once on the single call out of main(): shadow type, texture filter
    // and anisotropy from ContentManager, tonemapping from
    // GfxScene::InitShaderGenerator. The managed-materials resource group that
    // shadow type selects is never destroyed, and the tonemap sub-render-state
    // is only registered with the shader generator if the CVar was true at that
    // moment - so nothing short of a new process can change any of them.
    if (g_startup_snapshot.valid)
    {
        if (App::gfx_shadow_type->getInt() != g_startup_snapshot.shadow_type)
        {
            need = GfxApplyNeed::RESTART;
            AppendDetail(g_pending_detail, "shadows");
        }
        // Anisotropy rides with the filter rather than getting its own entry:
        // the two are set by the same MaterialManager call and "texture
        // filtering" is the one phrase that names either for a player. Appended
        // once even when both moved.
        if (App::gfx_texture_filter->getInt() != g_startup_snapshot.texture_filter ||
            App::gfx_anisotropy->getInt() != g_startup_snapshot.anisotropy)
        {
            need = GfxApplyNeed::RESTART;
            AppendDetail(g_pending_detail, "texture filtering");
        }
        if (App::gfx_tonemap->getBool() != g_startup_snapshot.tonemap)
        {
            need = GfxApplyNeed::RESTART;
            AppendDetail(g_pending_detail, "tone mapping");
        }
    }

    if (g_terrain_snapshot.valid)
    {
        std::string reload_detail;
        if (App::gfx_shadow_cascades->getInt() != g_terrain_snapshot.shadow_cascades)
            AppendDetail(reload_detail, "shadow detail");
        if (App::gfx_vegetation_mode->getInt() != g_terrain_snapshot.vegetation)
            AppendDetail(reload_detail, "vegetation");
        if (App::gfx_sight_range->getInt() != g_terrain_snapshot.sight_range)
            AppendDetail(reload_detail, "view distance");
        if (App::gfx_particles_mode->getInt() != g_terrain_snapshot.particles ||
            App::gfx_particle_budget->getInt() != g_terrain_snapshot.particle_budget)
            AppendDetail(reload_detail, "particle budget");
        if (App::gfx_skidmark_length->getInt() != g_terrain_snapshot.skidmark_length ||
            App::gfx_skidmark_segments->getInt() != g_terrain_snapshot.skidmark_segments)
            AppendDetail(reload_detail, "skidmark budget");
        if (App::gfx_enable_videocams->getInt() != g_terrain_snapshot.videocams ||
            App::gfx_videocam_scale->getFloat() != g_terrain_snapshot.videocam_scale)
            AppendDetail(reload_detail, "vehicle cameras");
        if (App::gfx_surveymap_resolution->getInt() != g_terrain_snapshot.surveymap_resolution)
            AppendDetail(reload_detail, "overview map");

        if (!reload_detail.empty())
        {
            if (need == GfxApplyNeed::NONE)
                need = GfxApplyNeed::RELOAD;
            AppendDetail(g_pending_detail, reload_detail.c_str());
        }
    }

    return need;
}

const char* RoR::GfxPendingApplyDetail()
{
    return g_pending_detail.c_str();
}

GfxQualityLevel RoR::AutoPickGfxQuality()
{
#ifdef __ANDROID__
    // Total RAM is the one classifier that is cheap, universal and roughly
    // monotonic with GPU class in the Android market. The reference device
    // (3.8 GB usable) is the measured LOW anchor; 12 GB phones ship flagship
    // SoCs. The band between is MEDIUM by design: its shadow cost is about half
    // of HIGH's, so a wrong guess degrades gracefully in both directions.
    const long pages = sysconf(_SC_PHYS_PAGES);
    const long page_size = sysconf(_SC_PAGE_SIZE);
    if (pages > 0 && page_size > 0)
    {
        const double gib = static_cast<double>(pages) *
                           static_cast<double>(page_size) / (1024.0 * 1024.0 * 1024.0);
        if (gib <= 4.5) return GfxQualityLevel::LOW;
        if (gib <= 7.5) return GfxQualityLevel::MEDIUM;
        return GfxQualityLevel::HIGH;
    }
    return GfxQualityLevel::LOW; // Unreadable /proc: assume entry hardware.
#else
    return GfxQualityLevel::HIGH;
#endif
}
