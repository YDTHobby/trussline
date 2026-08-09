// Trussline solver harness - TLSCENE1 through TLSCENE5 loader.
//
// Reads the flat binary scene files written by the desktop application's
// `ExportActorSolverScene` (source/main/physics/ActorSceneExport.h, V-57) into
// the C ABI's own record types, so real vehicles can replace the synthetic
// lattice. The two sides share no code on purpose: this loader is written
// against the documented file layout, so a layout drift breaks loudly here
// instead of silently corrupting both ends the same way.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef TRUSSLINE_TLSCENE_LOADER_H
#define TRUSSLINE_TLSCENE_LOADER_H

#include "trussline_solver.h"

#include <string>
#include <vector>

namespace tlscene
{

struct Scene
{
    std::vector<tl_node_desc> nodes;
    std::vector<tl_beam_desc> beams;
    std::vector<tl_shock_desc> shocks; // TLSCENE3+; empty for older files
    std::vector<tl_hydro_desc> hydros; // TLSCENE4+; empty for older files
    std::vector<tl_wheel_desc> wheels; // TLSCENE5+; empty for older files
    uint32_t skipped_inter_actor_beams = 0;
    float physics_dt = 0.f;
    tl_vec3 origin = {0.f, 0.f, 0.f};
};

// Loads `path` into `out`. Returns true on success; on failure returns false
// and describes the problem in `out_error`. Validation is strict: magic,
// exact file size, physics_dt == TL_PHYSICS_DT, finite node/beam scalars,
// positive masses, and in-range non-self beam endpoints.
bool Load(const std::string& path, Scene& out, std::string& out_error);

} // namespace tlscene

#endif // TRUSSLINE_TLSCENE_LOADER_H
