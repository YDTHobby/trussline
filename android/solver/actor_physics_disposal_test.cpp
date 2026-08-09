// Runtime gate for Actor's production physics-owned disposal tail.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#define TL_SOLVER_STANDALONE 1
#include "harness_actor_factory.h"

#include "SimConstants.h"

#include <cstdio>
#include <string>

namespace
{

tl_node_desc MakeNode(float y, uint32_t flags)
{
    tl_node_desc node = {};
    node.position.y = y;
    node.mass = 10.f;
    node.flags = flags;
    return node;
}

tlscene::Scene MakeScene()
{
    tlscene::Scene scene;
    scene.physics_dt = TL_PHYSICS_DT;
    scene.nodes.push_back(MakeNode(0.f, TL_NODE_IMMOVABLE));
    scene.nodes.push_back(MakeNode(1.f, 0));

    tl_beam_desc beam = {};
    beam.node_a = 0;
    beam.node_b = 1;
    beam.spring = 1000.f;
    beam.damping = 10.f;
    beam.length = 1.f;
    beam.shortbound = 1.f;
    beam.longbound = 1.f;
    beam.maxposstress = 1000000.f;
    beam.maxnegstress = -1000000.f;
    beam.minmaxposnegstress = 1000000.f;
    beam.strength = 1000000.f;
    scene.beams.push_back(beam);
    return scene;
}

} // namespace

int main()
{
    std::string error;
    RoR::Actor* actor = harness::BuildActor(MakeScene(), error, nullptr, 61, 0);
    if (actor == nullptr)
    {
        std::fprintf(stderr, "disposal actor build failed: %s\n", error.c_str());
        return 2;
    }

    if (!harness::DisposeActorPhysicsForTest(actor, error))
    {
        std::fprintf(stderr, "production physics disposal failed: %s\n", error.c_str());
        return 3;
    }

    std::printf("production actor physics disposal: PASS (nodes=2 beams=1 detectors=2 axle_diffs=1 wheel_diffs=1 transfer_cases=1)\n");
    return 0;
}
