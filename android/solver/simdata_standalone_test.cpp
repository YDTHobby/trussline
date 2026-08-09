// Compiles the PRODUCTION SimData.h without any OGRE headers on the include
// path, proving the TL_SOLVER_STANDALONE seam (SimVec3/SimQuat/SimColour,
// guarded message-layer structs) is a working build, not just a contract.
//
// This is a compile/link/layout test: it instantiates the physics-side value
// structs and checks the seam types' layout. It runs no solver math - the
// production force loop still lives application-side.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#define TL_SOLVER_STANDALONE 1
#include "SimData.h"

#include <cstdio>

using namespace RoR;

static_assert(sizeof(SimVec3) == 12, "SimVec3 layout");
static_assert(sizeof(SimQuat) == 16, "SimQuat layout");
static_assert(sizeof(SimColour) == 16, "SimColour layout");

int main()
{
    int failures = 0;

    // node_t: the solver's core struct. Its own constructor memsets it - the
    // POD-ness the V-2 audit relies on.
    node_t node(7);
    if (node.pos != 7) { std::fprintf(stderr, "FAIL: node ctor pos\n"); ++failures; }
    node.RelPosition = Vec3(1.f, 2.f, 3.f);
    node.Velocity = Vec3(0.5f, 0.f, -0.5f);
    node.Forces += node.Velocity * 2.f;
    if (node.Forces.dotProduct(Vec3(1.f, 0.f, 0.f)) != 1.f)
    {
        std::fprintf(stderr, "FAIL: Vec3 math through node storage\n");
        ++failures;
    }

    // collision_box_t: aggregate with seam-typed boxes and quaternions.
    collision_box_t box;
    box.lo = Vec3(-1.f, -1.f, -1.f);
    box.hi = Vec3(1.f, 1.f, 1.f);
    if (box.rot.w != 1.f || box.rot.x != 0.f)
    {
        std::fprintf(stderr, "FAIL: SimQuat identity default\n");
        ++failures;
    }

    // ground_model_t: force-loop friction data with a seam-typed fx colour.
    ground_model_t gm;
    if (sizeof(gm.fx_colour) != 16) { std::fprintf(stderr, "FAIL: colour size\n"); ++failures; }

    // Sizes only for types whose constructors live application-side.
    const size_t sizes = sizeof(beam_t) + sizeof(shock_t) + sizeof(hydrobeam_t) +
                         sizeof(wheel_t) + sizeof(commandbeam_t) + sizeof(soundsource_t);
    if (sizes == 0) { std::fprintf(stderr, "FAIL: struct sizes\n"); ++failures; }

    if (failures == 0)
        std::printf("SimData standalone: PASS (node_t=%u beam_t=%u bytes)\n",
                    static_cast<unsigned>(sizeof(node_t)), static_cast<unsigned>(sizeof(beam_t)));
    return failures == 0 ? 0 : 1;
}
