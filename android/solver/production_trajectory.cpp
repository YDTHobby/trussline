// Trussline solver harness - steps the PRODUCTION force loop on a real
// vehicle and dumps final node positions in the solver_bench trajectory
// format (TLTRJ01), so the existing cross-compiler comparison tooling works
// unchanged. This is the ROADMAP 1.2 Step 3 closure vehicle: the determinism
// claim is production-MSVC vs production-NDK on identical inputs - it is NOT
// a kernel-vs-production comparison (the kernel's world model differs by
// design; see DECISIONS.md V-69).
//
// Driver semantics: the whole run is one application frame of N substeps -
// `CalcForcesEulerPrepare(i==0)` then `CalcForcesEulerCompute(i==0, N)` then
// `CalcBeamsInterActor()` per substep, mirroring
// `ActorManager::UpdatePhysicsSimulation()`. The steering profile is
// solver_bench's piecewise-linear ramp applied to `ar_hydro_dir_command`,
// which is the production input seam (the app writes the same field from
// input events).
//
// SPDX-License-Identifier: GPL-3.0-or-later

#define TL_SOLVER_STANDALONE 1
#include "harness_actor_factory.h"

#include "Actor.h"
#include "SimConstants.h"
#include "SimData.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace RoR
{
// The production entry points are private to Actor; the application's driver
// is ActorManager (a friend). Standalone, this struct is the friend
// (TL_SOLVER_STANDALONE block in Actor.h) and mirrors the same call order as
// `ActorManager::UpdatePhysicsSimulation()`.
struct HarnessDriver
{
    static bool Substep(Actor* actor, bool do_update, int num_steps)
    {
        if (!actor->CalcForcesEulerPrepare(do_update))
            return false;
        actor->CalcForcesEulerCompute(do_update, num_steps);
        actor->CalcBeamsInterActor();
        return true;
    }
};
} // namespace RoR

namespace
{

// Deterministic steering input, duplicated verbatim from solver_bench.cpp:
// piecewise linear over the run's quarters (0 -> +1 -> -1 -> 0 -> hold).
// Plain IEEE add/mul/div only - no libm - so both compilers produce
// identical inputs bit-for-bit.
float steerProfile(int step, int total_steps)
{
    const float quarter = static_cast<float>(total_steps) * 0.25f;
    const float s = static_cast<float>(step);
    if (s < quarter)
        return s / quarter;
    if (s < 2.f * quarter)
        return 1.f - 2.f * ((s - quarter) / quarter);
    if (s < 3.f * quarter)
        return -1.f + ((s - 2.f * quarter) / quarter);
    return 0.f;
}

struct DumpVec3
{
    float x, y, z;
};

tl_node_desc MakeNode(float x, float y, float z, uint32_t flags)
{
    tl_node_desc node = {};
    node.position.x = x;
    node.position.y = y;
    node.position.z = z;
    node.mass = 1.f;
    node.flags = flags;
    return node;
}

int RunProductionWheelSmoke()
{
    // One two-node wheel around a fixed X axis, high above the flat plane.
    // Opposite outer-node velocity supplies known wheel motion; explicit
    // torque proves CalcWheels writes its production force/retorque state.
    tlscene::Scene scene;
    scene.physics_dt = TL_PHYSICS_DT;
    scene.nodes.push_back(MakeNode(-0.5f, 10.f, 0.f, TL_NODE_IMMOVABLE)); // axis 0 / near attach
    scene.nodes.push_back(MakeNode( 0.5f, 10.f, 0.f, TL_NODE_IMMOVABLE)); // axis 1
    scene.nodes.push_back(MakeNode(-0.5f, 11.f, 0.f, TL_NODE_IMMOVABLE)); // reaction arm
    scene.nodes.push_back(MakeNode(-0.5f, 10.f, 1.f, 0));
    scene.nodes.push_back(MakeNode( 0.5f, 10.f, 1.f, 0));

    tl_wheel_desc wheel = {};
    wheel.node_count = 2;
    wheel.nodes[0] = 3;
    wheel.nodes[1] = 4;
    wheel.arm_node = 2;
    wheel.near_attach_node = 0;
    wheel.axis_node_0 = 0;
    wheel.axis_node_1 = 1;
    wheel.braking = TL_WHEEL_BRAKING_NONE;
    wheel.propulsion = TL_WHEEL_PROPULSION_NONE;
    wheel.radius = 1.f;
    wheel.mass = 2.f;
    scene.wheels.push_back(wheel);

    std::string error;
    RoR::Actor* actor = harness::BuildActor(scene, error);
    if (actor == nullptr)
    {
        std::fprintf(stderr, "wheel smoke actor build failed: %s\n", error.c_str());
        return 3;
    }

    actor->ar_nodes[3].Velocity = RoR::SimVec3(0.f, -2.f, 0.f);
    actor->ar_nodes[4].Velocity = RoR::SimVec3(0.f, -2.f, 0.f);
    actor->ar_wheels[0].wh_torque = 100.f;
    if (!RoR::HarnessDriver::Substep(actor, false, 1))
    {
        std::fprintf(stderr, "wheel smoke physics refused to run\n");
        return 4;
    }

    const RoR::wheel_t& result = actor->ar_wheels[0];
    const float applied_force = actor->ar_nodes[3].Forces.length() + actor->ar_nodes[4].Forces.length();
    if (actor->ar_num_wheels != 1 || result.wh_speed < 1.f ||
        result.wh_last_torque != 100.f || result.wh_torque != 0.f ||
        result.wh_last_retorque == 0.f || applied_force == 0.f)
    {
        std::fprintf(stderr,
            "wheel smoke mismatch: count=%d speed=%g last=%g torque=%g retorque=%g force=%g\n",
            actor->ar_num_wheels, result.wh_speed, result.wh_last_torque,
            result.wh_torque, result.wh_last_retorque, applied_force);
        return 5;
    }

    std::printf("production CalcWheels smoke: PASS (speed=%g, retorque=%g, force=%g)\n",
                result.wh_speed, result.wh_last_retorque, applied_force);
    return 0;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc == 2 && std::strcmp(argv[1], "--wheel-smoke") == 0)
        return RunProductionWheelSmoke();

    // Same argument shape as solver_bench's --trajectory mode so
    // compare-trajectories.ps1 works unchanged via -HostExecutable/
    // -AndroidExecutable: --trajectory <steps> <out> <scene> [actors] [steer].
    // The harness world is single-actor; any other count is refused.
    const bool write_trajectory = argc >= 2 && std::strcmp(argv[1], "--trajectory") == 0;
    const bool run_benchmark = argc >= 2 && std::strcmp(argv[1], "--benchmark") == 0;
    if ((!write_trajectory && !run_benchmark) ||
        (write_trajectory && argc < 5) || (run_benchmark && argc < 4))
    {
        std::fprintf(stderr,
            "usage: %s --trajectory <steps> <output.bin> <scene.tlscene> [actors] [steer]\n"
            "       %s --benchmark <steps> <scene.tlscene> [substeps-per-frame] [steer]\n",
            argv[0], argv[0]);
        return 2;
    }
    const int steps = std::atoi(argv[2]);
    const char* output_path = write_trajectory ? argv[3] : nullptr;
    const char* scene_path = write_trajectory ? argv[4] : argv[3];
    bool steer = false;
    int actors = 1;
    int substeps_per_frame = 67; // 29.85 fps at the fixed 2 kHz timestep.
    const int first_optional_arg = write_trajectory ? 5 : 4;
    for (int a = first_optional_arg; a < argc; ++a)
    {
        if (std::strcmp(argv[a], "steer") == 0)
            steer = true;
        else if (run_benchmark)
            substeps_per_frame = std::atoi(argv[a]);
        else
            actors = std::atoi(argv[a]);
    }
    if (steps <= 0)
    {
        std::fprintf(stderr, "need a positive step count\n");
        return 2;
    }
    if (actors != 1)
    {
        std::fprintf(stderr, "the production harness is single-actor (got %d)\n", actors);
        return 2;
    }
    if (substeps_per_frame <= 0)
    {
        std::fprintf(stderr, "need a positive substeps-per-frame value\n");
        return 2;
    }

    tlscene::Scene scene;
    std::string error;
    if (!tlscene::Load(scene_path, scene, error))
    {
        std::fprintf(stderr, "scene load failed: %s\n", error.c_str());
        return 3;
    }

    RoR::Actor* actor = harness::BuildActor(scene, error);
    if (actor == nullptr)
    {
        std::fprintf(stderr, "actor build failed: %s\n", error.c_str());
        return 3;
    }

    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    for (int i = 0; i < steps; ++i)
    {
        if (steer)
            actor->ar_hydro_dir_command = steerProfile(i, steps);

        const bool do_update = write_trajectory ? (i == 0) : (i % substeps_per_frame == 0);
        const int frame_steps = write_trajectory ? steps : substeps_per_frame;
        if (!RoR::HarnessDriver::Substep(actor, do_update, frame_steps))
        {
            std::fprintf(stderr, "physics refused to run at step %d\n", i);
            return 4;
        }
    }
    const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now();

    if (run_benchmark)
    {
        const double total_us =
            std::chrono::duration<double, std::micro>(end - start).count();
        const double us_per_step = total_us / static_cast<double>(steps);
        std::printf(
            "production benchmark: %d steps, %d nodes, %d beams, %d wheels, "
            "%d substeps/frame, %.3f us/step, %.2f%% of 500 us budget%s\n",
            steps, actor->ar_num_nodes, actor->ar_num_beams, actor->ar_num_wheels,
            substeps_per_frame, us_per_step, us_per_step / 500.0 * 100.0,
            steer ? ", steered" : "");
        return 0;
    }

    std::vector<DumpVec3> positions(static_cast<size_t>(actor->ar_num_nodes));
    for (int i = 0; i < actor->ar_num_nodes; ++i)
    {
        positions[static_cast<size_t>(i)].x = static_cast<float>(actor->ar_nodes[i].AbsPosition.x);
        positions[static_cast<size_t>(i)].y = static_cast<float>(actor->ar_nodes[i].AbsPosition.y);
        positions[static_cast<size_t>(i)].z = static_cast<float>(actor->ar_nodes[i].AbsPosition.z);
    }

    FILE* output = std::fopen(output_path, "wb");
    if (output == nullptr)
    {
        std::fprintf(stderr, "cannot open output: %s\n", output_path);
        return 5;
    }
    const char magic[8] = {'T', 'L', 'T', 'R', 'J', '0', '1', '\0'};
    const uint32_t version = 1;
    const uint32_t steps_u = static_cast<uint32_t>(steps);
    const uint32_t node_count = static_cast<uint32_t>(positions.size());
    bool ok = std::fwrite(magic, sizeof(magic), 1, output) == 1 &&
              std::fwrite(&version, sizeof(version), 1, output) == 1 &&
              std::fwrite(&steps_u, sizeof(steps_u), 1, output) == 1 &&
              std::fwrite(&node_count, sizeof(node_count), 1, output) == 1 &&
              std::fwrite(positions.data(), sizeof(DumpVec3), positions.size(), output) == positions.size();
    std::fclose(output);
    if (!ok)
    {
        std::fprintf(stderr, "trajectory write failed: %s\n", output_path);
        return 5;
    }

    std::printf("production trajectory: %d steps, %u nodes, %d wheels -> %s\n",
                steps, static_cast<unsigned>(node_count), actor->ar_num_wheels, output_path);
    return 0;
}
