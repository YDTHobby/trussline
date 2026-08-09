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
/// @brief The one definition of the Low/Medium/High graphics presets (V-161).

#pragma once

namespace RoR {

/// Ordered by cost. CUSTOM is never *applied* - it is what detection reports
/// when the individual CVars match no preset.
enum class GfxQualityLevel
{
    LOW    = 0,
    MEDIUM = 1,
    HIGH   = 2,
    CUSTOM = 3,
};

/// Set every preset-managed CVar for `level`. No-op on CUSTOM.
///
/// This is the single source of truth. The previous tiers lived as two
/// duplicated assignment blocks inside GUI draw functions, which is exactly how
/// V-160's finding happened: the top tier switched `gfx_envmap_enabled` on -
/// 12 ms/frame, 18% of the reference device's frame - for a reflection that no
/// shipped material samples. A preset defined in UI code is tuned by whoever
/// last edited the UI; a preset defined here is tuned against DECISIONS.md.
void ApplyGfxQualityPreset(GfxQualityLevel level);

/// Which preset the current CVar values correspond to, or CUSTOM.
GfxQualityLevel DetectGfxQualityPreset();

/// Increments every time a preset is applied. Lets a subsystem holding its own
/// copy of the user's settings - the thermal governor's baseline - notice that
/// the player made a new choice, without anyone having to call into it.
unsigned GfxPresetGeneration();

/// Pick a preset for this device. Called once, on first launch (no config file).
///
/// Honesty note: only the LOW class is *measured* - the reference device
/// (3.8 GB, Mali-G52) sustains ~27 fps on it (V-160). The RAM thresholds above
/// that are classification guesses, deliberately conservative: over-shooting a
/// tier costs a new player their first impression, under-shooting costs two
/// taps in the menu.
GfxQualityLevel AutoPickGfxQuality();

/// The three display names, indexed by LOW/MEDIUM/HIGH. CUSTOM is internal
/// detection state only and is never presented as a fourth shipping choice.
const char* const* GfxQualityNames();

/// What a changed graphics setting still needs before the player can see it.
/// Ordered by severity - RESTART implies everything RELOAD would have done.
///
/// The comments below are the *complete* bound sets, not examples. Anything a
/// preset writes that is consumed once and then never re-read has to appear in
/// one of them, or the UI will report NONE and the player will be told a change
/// took effect that did not.
enum class GfxApplyNeed
{
    NONE = 0,
    //! Consumed while a terrain loads: shadow cascades, vegetation, sight
    //! range, particle budget, skidmark budget, vehicle cameras, overview map
    //! resolution.
    RELOAD,
    //! Consumed once at startup: shadow type, texture filtering, anisotropy,
    //! tonemapping. Shadow type selects a managed-materials resource group that
    //! is never destroyed; the other three are read once by ContentManager and
    //! GfxScene::InitShaderGenerator on the single call out of main().
    RESTART,
};

/// Which set of values the running process has actually consumed.
enum class GfxApplyScope
{
    STARTUP,  //!< Call once content init has read the restart-bound CVars.
    TERRAIN,  //!< Call at the end of a successful terrain load.
};

/// Record what this process is currently *running*, as opposed to what the
/// CVars now say.
///
/// The preset UI cannot answer "will this do anything?" by looking at the CVars
/// alone - writing them is exactly what the UI already does, and
/// `DetectGfxQualityPreset` will happily report the new tier on the next frame
/// while the running frame still has the old shadows, vegetation and filtering.
/// Comparing against a snapshot of what was consumed is what makes the
/// difference visible, and it works no matter which surface did the writing:
/// the preset row, the individual combos in GameSettings, or the console.
void SnapshotGfxApplyState(GfxApplyScope scope);

/// Severity of the gap between the CVars and what is running. NONE when they
/// agree, which is also what it returns before the first snapshot is taken.
GfxApplyNeed GfxPendingApply();

/// The settings that are waiting, as a display list ("shadows, texture
/// filtering"). Empty string when nothing is pending. Points at internal
/// storage that the next call overwrites.
const char* GfxPendingApplyDetail();

} // namespace RoR
