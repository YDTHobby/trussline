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
/// Exports a spawned actor's node/beam arrays as a flat binary scene, so the
/// standalone solver harness can be fed real vehicles instead of a synthetic
/// lattice (ROADMAP 1.2 Step 4).
///
/// This writes *spawn state*, not a trajectory: it is the input a solver needs
/// to reconstruct the actor, captured immediately after spawning.
///
/// File layout — little-endian, tightly packed, all offsets fixed:
///
///     char     magic[8]      "TLSCENE5"
///     uint32   node_count
///     uint32   beam_count
///     uint32   skipped_inter_actor_beams
///     float    physics_dt            (PHYSICS_DT the export was taken under)
///     float    origin[3]             (Actor::ar_origin; node positions are relative to it)
///     node_count * { float x, y, z;  float mass;  uint32 flags }
///     beam_count * {
///         uint32 node_a, node_b;
///         float  spring, damping, length;
///         uint32 flags;
///         float  shortbound, longbound;
///         uint32 beam_type;          (0 normal, 1 hydro, 2 virtual — explicit map)
///         float  maxposstress, maxnegstress, minmaxposnegstress, strength, plastic_coef;
///         float  interp_spring, interp_damp;   (SHOCK1 targets: shock sbd values for
///                                               hydro shocks, DEFAULT_SPRING/DAMP otherwise)
///     }
///     uint32   shock_count               (SHOCK2/SHOCK3 beams with shock data)
///     shock_count * {
///         uint32 beam_index;             (index in the beam records above)
///         float  springin, dampin, sprogin, dprogin;
///         float  springout, dampout, sprogout, dprogout;
///         float  splitin, dslowin, dfastin;
///         float  splitout, dslowout, dfastout;
///         float  sbd_spring, sbd_damp;
///         uint32 flags;                  (bit 0 = SOFTBUMP, explicit map)
///     }
///     uint32   hydro_count               (steering/actuator beams)
///     hydro_count * {
///         uint32 beam_index;             (index in the beam records above)
///         float  ref_length, speed;
///         uint32 flags;                  (explicit map of HYDRO_FLAG_*)
///         uint32 has_animators;
///         float  inertia_start_delay, inertia_stop_delay;
///         uint32 inertia_has_curves;
///     }
///     uint32   wheel_count               (production CalcWheels inputs)
///     wheel_count * {
///         uint32 node_count;
///         uint32 nodes[50];              (unused slots are UINT32_MAX)
///         uint32 arm_node, near_attach_node, axis_node_0, axis_node_1;
///         uint32 braking, propulsion;    (explicit ABI enum maps)
///         float  radius, mass;
///     }
///
/// The record layouts match `tl_node_desc`, `tl_beam_desc`, `tl_shock_desc`,
/// `tl_hydro_desc`, and `tl_wheel_desc` in
/// `android/solver/trussline_solver.h` field-for-field,
/// so a loader can read them straight into the C ABI's structs. The loader
/// also still accepts the earlier TLSCENE1 (24-byte beam records, no
/// deformation data), TLSCENE2 (no shock table), TLSCENE3 (no hydro table),
/// and TLSCENE4 (no wheel table) layouts.
///
/// Beam flag values are the ABI's, **not** `RoR::SpecialBeam`'s: the two
/// orderings disagree (the ABI has TRIGGER=2, SHOCK2=3, SHOCK3=4 where RoR has
/// SHOCK2=2, SHOCK3=3, TRIGGER=4), so the export maps them explicitly. Casting
/// one to the other would silently mislabel every shock and trigger beam. The
/// same applies to `beam_type` (`RoR::BeamType`).

#pragma once

#include <string>

namespace RoR {

class Actor;

/// Writes `actor`'s spawn-state node/beam arrays to `path`.
/// @return true if the file was written; logs and returns false otherwise.
bool ExportActorSolverScene(Actor* actor, std::string const& path);

} // namespace RoR
