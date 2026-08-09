// Trussline solver harness - builds a real RoR::Actor from a TLSCENE file.
//
// This is the exact inverse of the application's exporter mapping
// (source/main/physics/ActorSceneExport.cpp): node/beam/shock/hydro records
// are written back into the production `node_t`/`beam_t`/`shock_t`/
// `hydrobeam_t` structures that `Actor::CalcForcesEulerCompute` iterates.
// Scenes carrying features the file format cannot faithfully round-trip
// (trigger beams, animator hydros, inertia curves, shocks2/3 beams without a
// shock-table record) are rejected loudly instead of silently degraded.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef TRUSSLINE_HARNESS_ACTOR_FACTORY_H
#define TRUSSLINE_HARNESS_ACTOR_FACTORY_H

#include "tlscene_loader.h"

#include <string>

namespace RoR { class Actor; class ActorManager; }

namespace harness
{

// Returns a heap-constructed Actor populated from `scene`, or nullptr with
// `out_error` describing why the scene cannot be represented. The returned
// pointer is deliberately raw. Most trajectory tests retain the historical
// process-lifetime fixture; disposal-focused tests must use
// DisposeActorPhysicsForTest so `~Actor` sees the required DISPOSED state.
RoR::Actor* BuildActor(const tlscene::Scene& scene, std::string& out_error,
                       RoR::ActorManager* manager = nullptr,
                       int instance_id = -1, int vector_index = 0);

// Installs representative point-detector/differential resources, invokes the
// private production physics-disposal tail, validates its disposed/count state,
// and destroys the Actor. Only valid for a fresh harness Actor with no handles.
bool DisposeActorPhysicsForTest(RoR::Actor* actor, std::string& out_error);

} // namespace harness

#endif // TRUSSLINE_HARNESS_ACTOR_FACTORY_H
