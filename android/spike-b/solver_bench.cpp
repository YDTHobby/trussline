// Trussline Spike B - node/beam solver cost at 2 kHz.
//
// This harness consumes only the C API in trussline_solver.h. The library is
// an extraction seed containing faithful transcriptions of Actor::CalcBeams
// and Actor::CalcNodes; it is still a LOWER BOUND, not the complete solver.
// Wheels, shocks2/3, hydros, commands, ties, ropes, triggers, engine,
// aerodynamics, buoyancy, replay, and real terrain collision remain excluded.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "trussline_solver.h"
#include "tlscene_loader.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace
{

struct VehicleData
{
    std::vector<tl_node_desc> nodes;
    std::vector<tl_beam_desc> beams;
    std::vector<tl_shock_desc> shocks;
    std::vector<tl_hydro_desc> hydros;
};

// Deterministic steering input for trajectory runs: piecewise linear over the
// run's quarters (0 -> +1 -> -1 -> 0 -> hold). Plain IEEE add/mul/div only -
// no libm - so both compilers produce identical inputs bit-for-bit.
static float steerProfile(int step, int total_steps)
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

struct Case
{
    const char* name;
    int nodes;
    int beams;
    int actors;
};

class SceneRandom
{
public:
    SceneRandom() : m_state(0x12345678u) {}

    uint32_t next()
    {
        uint32_t value = m_state;
        value ^= value << 13;
        value ^= value >> 17;
        value ^= value << 5;
        m_state = value;
        return value;
    }

    float jitter()
    {
        const float unit = static_cast<float>(next() >> 8) * (1.f / 16777216.f);
        return unit * 0.1f - 0.05f;
    }

private:
    uint32_t m_state;
};

static float squaredDistance(const tl_vec3& a, const tl_vec3& b)
{
    const float x = a.x - b.x;
    const float y = a.y - b.y;
    const float z = a.z - b.z;
    return x * x + y * y + z * z;
}

static VehicleData buildVehicle(int node_count, int beam_count)
{
    VehicleData result;
    result.nodes.resize(static_cast<size_t>(node_count));
    result.beams.resize(static_cast<size_t>(beam_count));

    SceneRandom random;
    const int nodes_per_row = 4;
    for (int i = 0; i < node_count; ++i)
    {
        tl_node_desc& node = result.nodes[static_cast<size_t>(i)];
        const int row = i / nodes_per_row;
        const int column = i % nodes_per_row;
        node.position.x = column * 0.8f + random.jitter();
        node.position.y = 1.0f + random.jitter();
        node.position.z = row * 0.5f + random.jitter();
        node.mass = 20.f;
        node.flags = 0;
    }

    for (int i = 0; i < beam_count; ++i)
    {
        tl_beam_desc& beam = result.beams[static_cast<size_t>(i)];
        const int node_a = i % node_count;
        int node_b = (node_a + 1 + static_cast<int>(random.next() % 7u)) % node_count;
        if (node_b == node_a)
            node_b = (node_a + 1) % node_count;
        beam.node_a = static_cast<uint32_t>(node_a);
        beam.node_b = static_cast<uint32_t>(node_b);
        beam.spring = 9000000.f;
        beam.damping = 12000.f;
        beam.length = std::sqrt(squaredDistance(result.nodes[beam.node_a].position,
                                                result.nodes[beam.node_b].position));
        beam.flags = 0;
    }
    return result;
}

static bool check(bool condition, const char* message)
{
    if (!condition)
        std::fprintf(stderr, "API smoke failure: %s\n", message);
    return condition;
}

static bool runApiSmoke()
{
    tl_result result = TL_OK;
    tl_world_desc world_desc = {};
    world_desc.max_actors = 1;
    world_desc.max_nodes_per_actor = 16;
    world_desc.max_beams_per_actor = 32;
    tl_world* world = tl_world_create(&world_desc, &result);
    if (!check(world != NULL && result == TL_OK, "world creation"))
        return false;

    VehicleData vehicle = buildVehicle(8, 16);
    tl_actor_desc actor_desc = {};
    actor_desc.nodes = vehicle.nodes.data();
    actor_desc.node_count = vehicle.nodes.size();
    actor_desc.beams = vehicle.beams.data();
    actor_desc.beam_count = vehicle.beams.size();
    actor_desc.spawn_position.y = 2.f;
    const tl_actor_id actor = tl_actor_spawn(world, &actor_desc, &result);
    bool ok = check(actor != TL_INVALID_ACTOR && result == TL_OK, "actor spawn");

    tl_actor_state state = {};
    ok = check(tl_actor_read_state(world, actor, &state) == TL_OK,
               "state read") && ok;
    ok = check(state.node_count == 8 && state.beam_count == 16,
               "state counts") && ok;

    size_t required = 0;
    ok = check(tl_actor_read_nodes(world, actor, NULL, 0, &required) == TL_ERR_UNSUPPORTED &&
               required == 8, "readback capacity query") && ok;
    std::vector<tl_vec3> positions(required);
    size_t written = 0;
    ok = check(tl_actor_read_nodes(world, actor, positions.data(), positions.size(), &written) == TL_OK &&
               written == positions.size(), "node readback") && ok;

    uint32_t steps = 0;
    ok = check(tl_world_step(world, TL_PHYSICS_DT * 4.f, 2, &steps) == TL_OK && steps == 2,
               "substep clamp") && ok;
    ok = check(tl_actor_set_control(world, actor, TL_CTRL_THROTTLE, 0.5f) == TL_OK,
               "control input") && ok;
    ok = check(tl_actor_set_gear(world, actor, 2) == TL_OK,
               "gear input") && ok;

    tl_perf_stats perf = {};
    tl_world_get_perf(world, &perf);
    ok = check(perf.active_actors == 1 && perf.total_nodes == 8 && perf.total_beams == 16,
               "performance counters") && ok;
    ok = check(tl_actor_remove(world, actor) == TL_OK,
               "actor removal") && ok;
    tl_world_destroy(world);

    if (ok)
        std::printf("C API smoke: PASS (%s)\n", tl_build_info());
    return ok;
}

static bool runCase(const Case& test_case, int bench_steps, double& microseconds_per_step)
{
    tl_world_desc world_desc = {};
    world_desc.max_actors = static_cast<uint32_t>(test_case.actors);
    world_desc.max_nodes_per_actor = static_cast<uint32_t>(test_case.nodes);
    world_desc.max_beams_per_actor = static_cast<uint32_t>(test_case.beams);
    tl_result result = TL_OK;
    tl_world* world = tl_world_create(&world_desc, &result);
    if (world == NULL || result != TL_OK)
        return false;

    VehicleData vehicle = buildVehicle(test_case.nodes, test_case.beams);
    std::vector<tl_actor_id> actor_ids;
    for (int i = 0; i < test_case.actors; ++i)
    {
        tl_actor_desc actor_desc = {};
        actor_desc.nodes = vehicle.nodes.data();
        actor_desc.node_count = vehicle.nodes.size();
        actor_desc.beams = vehicle.beams.data();
        actor_desc.beam_count = vehicle.beams.size();
        actor_desc.spawn_position.x = static_cast<float>(i) * 20.f;
        const tl_actor_id id = tl_actor_spawn(world, &actor_desc, &result);
        if (id == TL_INVALID_ACTOR || result != TL_OK)
        {
            tl_world_destroy(world);
            return false;
        }
        actor_ids.push_back(id);
    }

    uint32_t steps = 0;
    for (int i = 0; i < 500; ++i)
    {
        if (tl_world_step(world, TL_PHYSICS_DT, 1, &steps) != TL_OK || steps != 1)
        {
            tl_world_destroy(world);
            return false;
        }
    }

    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    for (int i = 0; i < bench_steps; ++i)
    {
        if (tl_world_step(world, TL_PHYSICS_DT, 1, &steps) != TL_OK || steps != 1)
        {
            tl_world_destroy(world);
            return false;
        }
    }
    const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now();
    const double total_us = std::chrono::duration<double, std::micro>(end - start).count();
    microseconds_per_step = total_us / static_cast<double>(bench_steps);

    tl_actor_state state = {};
    const bool state_ok = !actor_ids.empty() &&
        tl_actor_read_state(world, actor_ids[0], &state) == TL_OK &&
        state.node_count == static_cast<uint32_t>(test_case.nodes);
    tl_world_destroy(world);
    return state_ok;
}

// `scene_path` NULL selects the synthetic 79-node lattice; otherwise the
// TLSCENE1/2 file is loaded and its real node/beam data is stepped instead.
// `actor_count` instances spawn at 20 m X offsets (matching runCase); the dump
// concatenates every actor's nodes in spawn order.
static bool writeTrajectory(const char* output_path, int trajectory_steps,
                            const char* scene_path, int actor_count, bool steer)
{
    VehicleData vehicle;
    if (scene_path != NULL)
    {
        tlscene::Scene scene;
        std::string error;
        if (!tlscene::Load(scene_path, scene, error))
        {
            std::fprintf(stderr, "scene load failed: %s\n", error.c_str());
            return false;
        }
        vehicle.nodes.swap(scene.nodes);
        vehicle.beams.swap(scene.beams);
        vehicle.shocks.swap(scene.shocks);
        vehicle.hydros.swap(scene.hydros);
    }
    else
    {
        vehicle = buildVehicle(79, 315);
    }

    tl_world_desc world_desc = {};
    world_desc.max_actors = static_cast<uint32_t>(actor_count);
    world_desc.max_nodes_per_actor = static_cast<uint32_t>(vehicle.nodes.size());
    world_desc.max_beams_per_actor = static_cast<uint32_t>(vehicle.beams.size());
    world_desc.deterministic = std::strstr(tl_build_info(), "fast-math=off") != NULL ? 1 : 0;
    tl_result result = TL_OK;
    tl_world* world = tl_world_create(&world_desc, &result);
    if (world == NULL || result != TL_OK)
    {
        std::fprintf(stderr, "deterministic world unavailable: result=%d (%s)\n",
                     static_cast<int>(result), tl_build_info());
        return false;
    }

    std::vector<tl_actor_id> actors;
    bool ok = true;
    for (int i = 0; ok && i < actor_count; ++i)
    {
        tl_actor_desc actor_desc = {};
        actor_desc.nodes = vehicle.nodes.data();
        actor_desc.node_count = vehicle.nodes.size();
        actor_desc.beams = vehicle.beams.data();
        actor_desc.beam_count = vehicle.beams.size();
        actor_desc.shocks = vehicle.shocks.empty() ? NULL : vehicle.shocks.data();
        actor_desc.shock_count = vehicle.shocks.size();
        actor_desc.hydros = vehicle.hydros.empty() ? NULL : vehicle.hydros.data();
        actor_desc.hydro_count = vehicle.hydros.size();
        actor_desc.spawn_position.x = static_cast<float>(i) * 20.f;
        const tl_actor_id actor = tl_actor_spawn(world, &actor_desc, &result);
        ok = actor != TL_INVALID_ACTOR && result == TL_OK;
        if (ok)
            actors.push_back(actor);
    }
    uint32_t steps_run = 0;
    for (int i = 0; ok && i < trajectory_steps; ++i)
    {
        if (steer)
        {
            const float input = steerProfile(i, trajectory_steps);
            for (size_t a = 0; ok && a < actors.size(); ++a)
                ok = tl_actor_set_control(world, actors[a], TL_CTRL_STEER, input) == TL_OK;
        }
        ok = ok && tl_world_step(world, TL_PHYSICS_DT, 1, &steps_run) == TL_OK && steps_run == 1;
    }

    std::vector<tl_vec3> positions(vehicle.nodes.size() * actors.size());
    for (size_t a = 0; ok && a < actors.size(); ++a)
    {
        size_t written = 0;
        ok = tl_actor_read_nodes(world, actors[a],
                                 positions.data() + a * vehicle.nodes.size(),
                                 vehicle.nodes.size(), &written) == TL_OK &&
             written == vehicle.nodes.size();
    }

    FILE* output = ok ? std::fopen(output_path, "wb") : NULL;
    if (output == NULL)
        ok = false;
    if (ok)
    {
        const char magic[8] = {'T', 'L', 'T', 'R', 'J', '0', '1', '\0'};
        const uint32_t version = 1;
        const uint32_t steps = static_cast<uint32_t>(trajectory_steps);
        const uint32_t node_count = static_cast<uint32_t>(positions.size());
        ok = std::fwrite(magic, sizeof(magic), 1, output) == 1 &&
             std::fwrite(&version, sizeof(version), 1, output) == 1 &&
             std::fwrite(&steps, sizeof(steps), 1, output) == 1 &&
             std::fwrite(&node_count, sizeof(node_count), 1, output) == 1 &&
             std::fwrite(positions.data(), sizeof(tl_vec3), positions.size(), output) == positions.size();
        std::fclose(output);
    }

    tl_world_destroy(world);
    if (ok)
        std::printf("trajectory: %d steps, %u nodes -> %s (%s)\n",
                    trajectory_steps, static_cast<unsigned>(positions.size()),
                    output_path, tl_build_info());
    else
        std::fprintf(stderr, "trajectory write failed: %s\n", output_path);
    return ok;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc >= 4 && std::strcmp(argv[1], "--trajectory") == 0)
    {
        const int trajectory_steps = std::max(1, std::atoi(argv[2]));
        const char* scene_path = argc >= 5 ? argv[4] : NULL;
        const int actor_count = argc >= 6 ? std::max(1, std::atoi(argv[5])) : 1;
        const bool steer = argc >= 7 && std::strcmp(argv[6], "steer") == 0;
        return writeTrajectory(argv[3], trajectory_steps, scene_path, actor_count, steer) ? 0 : 3;
    }

    if (argc >= 3 && std::strcmp(argv[1], "--scene-bench") == 0)
    {
        tlscene::Scene scene;
        std::string error;
        if (!tlscene::Load(argv[2], scene, error))
        {
            std::fprintf(stderr, "scene load failed: %s\n", error.c_str());
            return 4;
        }
        const int bench_steps_scene = argc >= 4 ? std::max(1, std::atoi(argv[3])) : 20000;
        Case scene_case = {argv[2],
                           static_cast<int>(scene.nodes.size()),
                           static_cast<int>(scene.beams.size()), 1};
        // runCase builds its own synthetic vehicle; bench the real one inline.
        tl_world_desc world_desc = {};
        world_desc.max_actors = 1;
        world_desc.max_nodes_per_actor = static_cast<uint32_t>(scene.nodes.size());
        world_desc.max_beams_per_actor = static_cast<uint32_t>(scene.beams.size());
        tl_result result = TL_OK;
        tl_world* world = tl_world_create(&world_desc, &result);
        if (world == NULL || result != TL_OK)
            return 4;
        tl_actor_desc actor_desc = {};
        actor_desc.nodes = scene.nodes.data();
        actor_desc.node_count = scene.nodes.size();
        actor_desc.beams = scene.beams.data();
        actor_desc.beam_count = scene.beams.size();
        actor_desc.shocks = scene.shocks.empty() ? NULL : scene.shocks.data();
        actor_desc.shock_count = scene.shocks.size();
        actor_desc.hydros = scene.hydros.empty() ? NULL : scene.hydros.data();
        actor_desc.hydro_count = scene.hydros.size();
        if (tl_actor_spawn(world, &actor_desc, &result) == TL_INVALID_ACTOR || result != TL_OK)
        {
            tl_world_destroy(world);
            return 4;
        }
        uint32_t steps = 0;
        for (int i = 0; i < 500; ++i)
            if (tl_world_step(world, TL_PHYSICS_DT, 1, &steps) != TL_OK)
            {
                tl_world_destroy(world);
                return 4;
            }
        const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        for (int i = 0; i < bench_steps_scene; ++i)
            if (tl_world_step(world, TL_PHYSICS_DT, 1, &steps) != TL_OK)
            {
                tl_world_destroy(world);
                return 4;
            }
        const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now();
        const double us_per_step =
            std::chrono::duration<double, std::micro>(end - start).count() /
            static_cast<double>(bench_steps_scene);
        tl_world_destroy(world);
        std::printf("scene bench: %s  %d nodes  %d beams  %.2f us/step  %.1f%% of 500 us budget (%s)\n",
                    scene_case.name, scene_case.nodes, scene_case.beams,
                    us_per_step, us_per_step / 500.0 * 100.0, tl_build_info());
        std::printf("LOWER BOUND: kernel excludes wheels/hydros/commands/etc; timing is host-only unless run on device.\n");
        return 0;
    }

    int bench_steps = 20000;
    if (argc > 1 && std::strcmp(argv[1], "--smoke") != 0)
        bench_steps = std::max(1, std::atoi(argv[1]));

    if (!runApiSmoke())
        return 1;

    const Case cases[] = {
        {"DAF semi (real: 79n/315b)", 79, 315, 1},
        {"Agora bus (real: 151n/675b)", 151, 675, 1},
        {"typical w/ wheels (est.)", 220, 1100, 1},
        {"heavy vehicle (est.)", 400, 2000, 1},
        {"4x DAF semi", 79, 315, 4}
    };

    std::printf("Trussline Spike B C-API seed @ 2000 Hz\n");
    std::printf("steps per case: %d (%.1f s simulated)\n\n",
                bench_steps, static_cast<double>(bench_steps) / 2000.0);
    std::printf("%-32s %6s %6s %10s %10s %9s\n",
                "case", "nodes", "beams", "us/step", "budget%", "verdict");
    std::printf("-------------------------------------------------------------------------------\n");

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
    {
        double microseconds_per_step = 0.0;
        if (!runCase(cases[i], bench_steps, microseconds_per_step))
        {
            std::fprintf(stderr, "benchmark setup/step failed for %s\n", cases[i].name);
            return 2;
        }
        const double budget_percent = microseconds_per_step / 500.0 * 100.0;
        const char* verdict = budget_percent < 30.0 ? "PASS" :
                              budget_percent < 100.0 ? "tight" : "FAIL";
        std::printf("%-32s %6d %6d %10.2f %9.1f%% %9s\n",
                    cases[i].name,
                    cases[i].nodes * cases[i].actors,
                    cases[i].beams * cases[i].actors,
                    microseconds_per_step, budget_percent, verdict);
    }

    std::printf("\nBudget%% = fraction of one core's 500 us real-time window.\n");
    std::printf("LOWER BOUND: full Actor extraction and device evidence remain open.\n");
    return 0;
}
