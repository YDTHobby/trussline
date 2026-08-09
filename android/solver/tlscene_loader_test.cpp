// TLSCENE1 loader contract test. Hermetic: writes its own scene bytes to a
// temp file, so it needs no exported vehicle data (which is deliberately not
// committed - see V-57 / R-21).
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "tlscene_loader.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace
{

int g_failures = 0;

void Check(bool condition, const char* label)
{
    if (!condition)
    {
        std::fprintf(stderr, "FAIL: %s\n", label);
        ++g_failures;
    }
}

void PutU32(std::vector<unsigned char>& buf, uint32_t v)
{
    buf.push_back(static_cast<unsigned char>(v & 0xffu));
    buf.push_back(static_cast<unsigned char>((v >> 8) & 0xffu));
    buf.push_back(static_cast<unsigned char>((v >> 16) & 0xffu));
    buf.push_back(static_cast<unsigned char>((v >> 24) & 0xffu));
}

void PutF32(std::vector<unsigned char>& buf, float v)
{
    uint32_t bits;
    std::memcpy(&bits, &v, sizeof(bits));
    PutU32(buf, bits);
}

// A valid two-node, one-beam scene.
std::vector<unsigned char> BuildValidScene()
{
    std::vector<unsigned char> buf;
    const char magic[8] = {'T', 'L', 'S', 'C', 'E', 'N', 'E', '1'};
    buf.insert(buf.end(), magic, magic + 8);
    PutU32(buf, 2);              // node_count
    PutU32(buf, 1);              // beam_count
    PutU32(buf, 3);              // skipped_inter_actor_beams
    PutF32(buf, TL_PHYSICS_DT);  // physics_dt
    PutF32(buf, 10.f); PutF32(buf, 20.f); PutF32(buf, 30.f);  // origin

    // node 0
    PutF32(buf, 0.f); PutF32(buf, 1.f); PutF32(buf, 2.f);
    PutF32(buf, 25.f);
    PutU32(buf, 1u);  // TL_NODE_IMMOVABLE
    // node 1
    PutF32(buf, 1.f); PutF32(buf, 1.f); PutF32(buf, 2.f);
    PutF32(buf, 30.f);
    PutU32(buf, 0u);

    // beam 0
    PutU32(buf, 0); PutU32(buf, 1);
    PutF32(buf, 9000000.f); PutF32(buf, 12000.f); PutF32(buf, 1.f);
    PutU32(buf, 6u);  // ROPE in ABI numbering
    return buf;
}

// A valid TLSCENE2 scene: same structure, extended beam record.
std::vector<unsigned char> BuildValidSceneV2()
{
    std::vector<unsigned char> buf;
    const char magic[8] = {'T', 'L', 'S', 'C', 'E', 'N', 'E', '2'};
    buf.insert(buf.end(), magic, magic + 8);
    PutU32(buf, 2);
    PutU32(buf, 1);
    PutU32(buf, 0);
    PutF32(buf, TL_PHYSICS_DT);
    PutF32(buf, 0.f); PutF32(buf, 0.f); PutF32(buf, 0.f);

    PutF32(buf, 0.f); PutF32(buf, 1.f); PutF32(buf, 2.f);
    PutF32(buf, 25.f);
    PutU32(buf, 4u);  // TL_NODE_CAB
    PutF32(buf, 1.f); PutF32(buf, 1.f); PutF32(buf, 2.f);
    PutF32(buf, 30.f);
    PutU32(buf, 0u);

    PutU32(buf, 0); PutU32(buf, 1);
    PutF32(buf, 9000000.f); PutF32(buf, 12000.f); PutF32(buf, 1.f);
    PutU32(buf, 1u);        // SHOCK1
    PutF32(buf, 0.2f);      // shortbound
    PutF32(buf, 0.3f);      // longbound
    PutU32(buf, 1u);        // beam_type hydro
    PutF32(buf, 400000.f);  // maxposstress
    PutF32(buf, -400000.f); // maxnegstress
    PutF32(buf, 400000.f);  // minmaxposnegstress
    PutF32(buf, 1000000.f); // strength
    PutF32(buf, 0.6f);      // plastic_coef
    PutF32(buf, 750000.f);  // interp_spring
    PutF32(buf, 900.f);     // interp_damp
    return buf;
}

// A valid TLSCENE3 scene: v2 layout plus a one-entry shock table on a SHOCK2 beam.
std::vector<unsigned char> BuildValidSceneV3()
{
    std::vector<unsigned char> buf = BuildValidSceneV2();
    buf[7] = '3';               // TLSCENE2 -> TLSCENE3
    // Retag the beam as SHOCK2 (flags at header 36 + 2 nodes (40) + 20 = 96)
    unsigned char shock2 = 3;   // ABI numbering
    buf[96] = shock2;
    PutU32(buf, 1);             // shock_count
    PutU32(buf, 0);             // beam_index
    PutF32(buf, 100.f);  PutF32(buf, 101.f); PutF32(buf, 102.f); PutF32(buf, 103.f);
    PutF32(buf, 200.f);  PutF32(buf, 201.f); PutF32(buf, 202.f); PutF32(buf, 203.f);
    PutF32(buf, 300.f);  PutF32(buf, 301.f); PutF32(buf, 302.f);
    PutF32(buf, 400.f);  PutF32(buf, 401.f); PutF32(buf, 402.f);
    PutF32(buf, 500.f);  PutF32(buf, 501.f);
    PutU32(buf, 1u);            // TL_SHOCK_SOFTBUMP
    return buf;
}

// A valid TLSCENE4 scene: v3 layout (empty shock table) plus one DIR hydro.
std::vector<unsigned char> BuildValidSceneV4()
{
    std::vector<unsigned char> buf = BuildValidSceneV2();
    buf[7] = '4';               // TLSCENE2 -> TLSCENE4 magic
    PutU32(buf, 0);             // shock_count
    PutU32(buf, 1);             // hydro_count
    PutU32(buf, 0);             // beam_index
    PutF32(buf, 1.f);           // ref_length
    PutF32(buf, 0.4f);          // speed
    PutU32(buf, 2u);            // TL_HYDRO_DIR
    PutU32(buf, 0u);            // has_animators
    PutF32(buf, 0.25f);         // inertia_start_delay (metadata)
    PutF32(buf, 0.5f);          // inertia_stop_delay (metadata)
    PutU32(buf, 0u);            // inertia_has_curves
    return buf;
}

// A valid TLSCENE5 scene: v4 layout plus one fixed-size production wheel.
std::vector<unsigned char> BuildValidSceneV5()
{
    std::vector<unsigned char> buf = BuildValidSceneV4();
    buf[7] = '5';               // TLSCENE4 -> TLSCENE5 magic
    PutU32(buf, 1);             // wheel_count
    PutU32(buf, 2);             // wheel node_count (alternating axis sides)
    PutU32(buf, 0); PutU32(buf, 1);
    for (uint32_t i = 2; i < TL_WHEEL_NODE_CAPACITY; ++i)
        PutU32(buf, UINT32_MAX);
    PutU32(buf, 0);             // arm_node
    PutU32(buf, 0);             // near_attach_node
    PutU32(buf, 0);             // axis_node_0
    PutU32(buf, 1);             // axis_node_1
    PutU32(buf, TL_WHEEL_BRAKING_FOOT_ONLY);
    PutU32(buf, TL_WHEEL_PROPULSION_BACKWARD);
    PutF32(buf, 0.5f);          // radius
    PutF32(buf, 55.f);          // rotational mass
    return buf;
}

std::string WriteTemp(const std::vector<unsigned char>& bytes, const char* name)
{
    std::string path = std::string("tlscene_test_") + name + ".bin";
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (f != NULL)
    {
        std::fwrite(bytes.data(), 1, bytes.size(), f);
        std::fclose(f);
    }
    return path;
}

void ExpectLoads(const std::vector<unsigned char>& bytes, const char* label)
{
    tlscene::Scene scene;
    std::string error;
    Check(tlscene::Load(WriteTemp(bytes, label), scene, error), label);
    if (!error.empty())
        std::fprintf(stderr, "  (%s: %s)\n", label, error.c_str());
}

void ExpectRejects(const std::vector<unsigned char>& bytes, const char* label)
{
    tlscene::Scene scene;
    std::string error;
    const bool loaded = tlscene::Load(WriteTemp(bytes, label), scene, error);
    Check(!loaded && !error.empty(), label);
}

} // namespace

int main()
{
    // Round-trip of every field.
    {
        tlscene::Scene scene;
        std::string error;
        const bool ok = tlscene::Load(WriteTemp(BuildValidScene(), "valid"), scene, error);
        Check(ok, "valid scene loads");
        if (ok)
        {
            Check(scene.nodes.size() == 2, "node count");
            Check(scene.beams.size() == 1, "beam count");
            Check(scene.skipped_inter_actor_beams == 3, "skipped count");
            Check(scene.physics_dt == TL_PHYSICS_DT, "dt");
            Check(scene.origin.x == 10.f && scene.origin.y == 20.f && scene.origin.z == 30.f, "origin");
            Check(scene.nodes[0].position.y == 1.f, "node position");
            Check(scene.nodes[0].mass == 25.f, "node mass");
            Check(scene.nodes[0].flags == 1u, "node flags");
            Check(scene.nodes[1].flags == 0u, "node flags default");
            Check(scene.beams[0].node_a == 0 && scene.beams[0].node_b == 1, "beam endpoints");
            Check(scene.beams[0].spring == 9000000.f, "beam spring");
            Check(scene.beams[0].damping == 12000.f, "beam damping");
            Check(scene.beams[0].length == 1.f, "beam length");
            Check(scene.beams[0].flags == 6u, "beam flags");
        }
    }

    // A loaded scene must be spawnable through the C ABI as-is.
    {
        tlscene::Scene scene;
        std::string error;
        Check(tlscene::Load(WriteTemp(BuildValidScene(), "spawn"), scene, error), "spawnable load");
        tl_world_desc world_desc = {};
        world_desc.max_actors = 1;
        world_desc.max_nodes_per_actor = static_cast<uint32_t>(scene.nodes.size());
        world_desc.max_beams_per_actor = static_cast<uint32_t>(scene.beams.size());
        tl_result result = TL_OK;
        tl_world* world = tl_world_create(&world_desc, &result);
        Check(world != NULL && result == TL_OK, "world for loaded scene");
        if (world != NULL)
        {
            tl_actor_desc desc = {};
            desc.nodes = scene.nodes.data();
            desc.node_count = scene.nodes.size();
            desc.beams = scene.beams.data();
            desc.beam_count = scene.beams.size();
            const tl_actor_id id = tl_actor_spawn(world, &desc, &result);
            Check(id != TL_INVALID_ACTOR && result == TL_OK, "loaded scene spawns");
            uint32_t steps = 0;
            Check(tl_world_step(world, TL_PHYSICS_DT, 1, &steps) == TL_OK && steps == 1,
                  "loaded scene steps");
            tl_world_destroy(world);
        }
    }

    // TLSCENE2: round-trip of the extended beam fields.
    {
        tlscene::Scene scene;
        std::string error;
        const bool ok = tlscene::Load(WriteTemp(BuildValidSceneV2(), "valid_v2"), scene, error);
        Check(ok, "v2 scene loads");
        if (ok)
        {
            Check(scene.nodes[0].flags == 4u, "v2 cab node flag");
            const tl_beam_desc& b = scene.beams[0];
            Check(b.flags == 1u, "v2 bounded flag");
            Check(b.shortbound == 0.2f && b.longbound == 0.3f, "v2 bounds");
            Check(b.beam_type == 1u, "v2 beam type");
            Check(b.maxposstress == 400000.f && b.maxnegstress == -400000.f, "v2 deform thresholds");
            Check(b.minmaxposnegstress == 400000.f, "v2 minmax");
            Check(b.strength == 1000000.f, "v2 strength");
            Check(b.plastic_coef == 0.6f, "v2 plasticity");
            Check(b.interp_spring == 750000.f && b.interp_damp == 900.f, "v2 interp targets");
        }
    }

    // v1 records must leave every extended field zero (spawn-default sentinel).
    {
        tlscene::Scene scene;
        std::string error;
        const bool ok = tlscene::Load(WriteTemp(BuildValidScene(), "v1_zeroed"), scene, error);
        Check(ok, "v1 back-compat load");
        if (ok)
        {
            const tl_beam_desc& b = scene.beams[0];
            Check(b.shortbound == 0.f && b.longbound == 0.f && b.beam_type == 0u &&
                  b.maxposstress == 0.f && b.maxnegstress == 0.f &&
                  b.minmaxposnegstress == 0.f && b.strength == 0.f &&
                  b.plastic_coef == 0.f && b.interp_spring == 0.f && b.interp_damp == 0.f,
                  "v1 extended fields zeroed");
        }
    }

    // TLSCENE3: shock table round-trip, and the loaded scene spawns/steps.
    {
        tlscene::Scene scene;
        std::string error;
        const bool ok = tlscene::Load(WriteTemp(BuildValidSceneV3(), "valid_v3"), scene, error);
        Check(ok, "v3 scene loads");
        if (ok)
        {
            Check(scene.shocks.size() == 1, "v3 shock count");
            const tl_shock_desc& s = scene.shocks[0];
            Check(s.beam_index == 0, "v3 shock beam index");
            Check(s.springin == 100.f && s.dampin == 101.f && s.sprogin == 102.f && s.dprogin == 103.f,
                  "v3 shock compression rates");
            Check(s.springout == 200.f && s.dampout == 201.f && s.sprogout == 202.f && s.dprogout == 203.f,
                  "v3 shock extension rates");
            Check(s.splitin == 300.f && s.dslowin == 301.f && s.dfastin == 302.f, "v3 shocks3 in");
            Check(s.splitout == 400.f && s.dslowout == 401.f && s.dfastout == 402.f, "v3 shocks3 out");
            Check(s.sbd_spring == 500.f && s.sbd_damp == 501.f, "v3 sbd rates");
            Check(s.flags == 1u, "v3 softbump flag");
            Check(scene.beams[0].flags == 3u, "v3 beam retagged SHOCK2");

            tl_world_desc world_desc = {};
            world_desc.max_actors = 1;
            world_desc.max_nodes_per_actor = 2;
            world_desc.max_beams_per_actor = 1;
            tl_result result = TL_OK;
            tl_world* world = tl_world_create(&world_desc, &result);
            Check(world != NULL, "v3 world");
            if (world != NULL)
            {
                tl_actor_desc desc = {};
                desc.nodes = scene.nodes.data();
                desc.node_count = scene.nodes.size();
                desc.beams = scene.beams.data();
                desc.beam_count = scene.beams.size();
                desc.shocks = scene.shocks.data();
                desc.shock_count = scene.shocks.size();
                const tl_actor_id id = tl_actor_spawn(world, &desc, &result);
                Check(id != TL_INVALID_ACTOR && result == TL_OK, "v3 scene spawns");
                uint32_t steps = 0;
                Check(tl_world_step(world, TL_PHYSICS_DT, 1, &steps) == TL_OK && steps == 1,
                      "v3 scene steps");
                tl_world_destroy(world);
            }
        }
    }

    // TLSCENE4: hydro table round-trip, and steering actually shortens the beam.
    {
        tlscene::Scene scene;
        std::string error;
        const bool ok = tlscene::Load(WriteTemp(BuildValidSceneV4(), "valid_v4"), scene, error);
        Check(ok, "v4 scene loads");
        if (ok)
        {
            Check(scene.shocks.empty(), "v4 empty shock table");
            Check(scene.hydros.size() == 1, "v4 hydro count");
            const tl_hydro_desc& h = scene.hydros[0];
            Check(h.beam_index == 0, "v4 hydro beam index");
            Check(h.ref_length == 1.f && h.speed == 0.4f, "v4 hydro rates");
            Check(h.flags == 2u, "v4 hydro DIR flag");
            Check(h.has_animators == 0u, "v4 hydro no animators");
            Check(h.inertia_start_delay == 0.25f && h.inertia_stop_delay == 0.5f,
                  "v4 inertia metadata");
            Check(h.inertia_has_curves == 0u, "v4 no inertia curves");

            tl_world_desc world_desc = {};
            world_desc.max_actors = 1;
            world_desc.max_nodes_per_actor = 2;
            world_desc.max_beams_per_actor = 1;
            tl_result result = TL_OK;
            tl_world* world = tl_world_create(&world_desc, &result);
            Check(world != NULL, "v4 world");
            if (world != NULL)
            {
                tl_actor_desc desc = {};
                desc.nodes = scene.nodes.data();
                desc.node_count = scene.nodes.size();
                desc.beams = scene.beams.data();
                desc.beam_count = scene.beams.size();
                desc.hydros = scene.hydros.data();
                desc.hydro_count = scene.hydros.size();
                const tl_actor_id id = tl_actor_spawn(world, &desc, &result);
                Check(id != TL_INVALID_ACTOR && result == TL_OK, "v4 scene spawns");
                // Full steering held for 250 substeps must displace the free
                // node: the hydro shortens the beam, pulling it toward the
                // immovable one.
                tl_vec3 before[2]; size_t written = 0;
                Check(tl_actor_read_nodes(world, id, before, 2, &written) == TL_OK && written == 2,
                      "v4 readback before");
                uint32_t steps = 0;
                bool stepped = true;
                for (int s = 0; stepped && s < 250; ++s)
                {
                    stepped = tl_actor_set_control(world, id, TL_CTRL_STEER, 1.f) == TL_OK &&
                              tl_world_step(world, TL_PHYSICS_DT, 1, &steps) == TL_OK;
                }
                Check(stepped, "v4 steered stepping");
                tl_vec3 after[2];
                Check(tl_actor_read_nodes(world, id, after, 2, &written) == TL_OK && written == 2,
                      "v4 readback after");
                const float dx = after[1].x - before[1].x;
                const float dy = after[1].y - before[1].y;
                const float dz = after[1].z - before[1].z;
                Check(dx * dx + dy * dy + dz * dz > 1e-6f, "v4 steering moved the free node");
                tl_world_destroy(world);
            }
        }
    }

    // v4 rejections: out-of-range hydro beam index, truncated hydro table.
    {
        std::vector<unsigned char> bad = BuildValidSceneV4();
        uint32_t out_of_range = 9;
        std::memcpy(&bad[bad.size() - 32], &out_of_range, sizeof(out_of_range));
        ExpectRejects(bad, "v4 hydro index out of range rejected");
    }
    {
        std::vector<unsigned char> bad = BuildValidSceneV4();
        bad.pop_back();
        ExpectRejects(bad, "v4 truncated hydro table rejected");
    }

    // TLSCENE5: fixed wheel table round-trip. The lower-bound C seed must
    // reject it explicitly rather than silently omitting the production path.
    {
        tlscene::Scene scene;
        std::string error;
        const bool ok = tlscene::Load(WriteTemp(BuildValidSceneV5(), "valid_v5"), scene, error);
        Check(ok, "v5 scene loads");
        if (ok)
        {
            Check(scene.wheels.size() == 1, "v5 wheel count");
            const tl_wheel_desc& w = scene.wheels[0];
            Check(w.node_count == 2 && w.nodes[0] == 0 && w.nodes[1] == 1,
                  "v5 wheel node indices");
            Check(w.arm_node == 0 && w.near_attach_node == 0 &&
                  w.axis_node_0 == 0 && w.axis_node_1 == 1,
                  "v5 wheel attachment indices");
            Check(w.braking == TL_WHEEL_BRAKING_FOOT_ONLY &&
                  w.propulsion == TL_WHEEL_PROPULSION_BACKWARD,
                  "v5 wheel modes");
            Check(w.radius == 0.5f && w.mass == 55.f, "v5 wheel scalars");

            tl_world_desc world_desc = {};
            world_desc.max_actors = 1;
            world_desc.max_nodes_per_actor = 2;
            world_desc.max_beams_per_actor = 1;
            tl_result result = TL_OK;
            tl_world* world = tl_world_create(&world_desc, &result);
            Check(world != NULL, "v5 seed world");
            if (world != NULL)
            {
                tl_actor_desc desc = {};
                desc.nodes = scene.nodes.data(); desc.node_count = scene.nodes.size();
                desc.beams = scene.beams.data(); desc.beam_count = scene.beams.size();
                desc.hydros = scene.hydros.data(); desc.hydro_count = scene.hydros.size();
                desc.wheels = scene.wheels.data(); desc.wheel_count = scene.wheels.size();
                const tl_actor_id id = tl_actor_spawn(world, &desc, &result);
                Check(id == TL_INVALID_ACTOR && result == TL_ERR_UNSUPPORTED,
                      "v5 seed refuses unimplemented wheels");
                tl_world_destroy(world);
            }
        }
    }

    // v5 rejections: malformed wheel topology and truncated fixed record.
    {
        std::vector<unsigned char> bad = BuildValidSceneV5();
        const size_t wheel_record = bad.size() - 236;
        uint32_t odd_count = 1;
        std::memcpy(&bad[wheel_record], &odd_count, sizeof(odd_count));
        ExpectRejects(bad, "v5 odd wheel node count rejected");
    }
    {
        std::vector<unsigned char> bad = BuildValidSceneV5();
        const size_t wheel_record = bad.size() - 236;
        uint32_t out_of_range = 9;
        std::memcpy(&bad[wheel_record + 4], &out_of_range, sizeof(out_of_range));
        ExpectRejects(bad, "v5 wheel node index rejected");
    }
    {
        std::vector<unsigned char> bad = BuildValidSceneV5();
        bad.pop_back();
        ExpectRejects(bad, "v5 truncated wheel table rejected");
    }

    // v3 rejections: out-of-range shock beam index, truncated shock table.
    {
        std::vector<unsigned char> bad = BuildValidSceneV3();
        // shock beam_index sits right after the 4-byte shock_count at the end
        uint32_t out_of_range = 9;
        std::memcpy(&bad[bad.size() - 72], &out_of_range, sizeof(out_of_range));
        ExpectRejects(bad, "v3 shock index out of range rejected");
    }
    {
        std::vector<unsigned char> bad = BuildValidSceneV3();
        bad.pop_back();
        ExpectRejects(bad, "v3 truncated shock table rejected");
    }

    // A v2 file truncated to the v1 record size must be rejected (size math).
    {
        std::vector<unsigned char> bad = BuildValidSceneV2();
        bad.resize(bad.size() - 40);  // strip the 40 extended bytes of the only beam
        ExpectRejects(bad, "v2 with v1-sized records rejected");
    }

    // Rejection cases. Each mutates one property of the valid scene.
    {
        std::vector<unsigned char> bad = BuildValidScene();
        bad[0] = 'X';
        ExpectRejects(bad, "bad magic rejected");
    }
    {
        std::vector<unsigned char> bad = BuildValidScene();
        bad.pop_back();
        ExpectRejects(bad, "truncated file rejected");
    }
    {
        std::vector<unsigned char> bad = BuildValidScene();
        bad.push_back(0);
        ExpectRejects(bad, "trailing bytes rejected");
    }
    {
        std::vector<unsigned char> bad = BuildValidScene();
        // physics_dt at offset 20: change to a different value
        PutF32(bad, 0.f);  // append then move: simpler to rebuild
        bad.resize(bad.size() - 4);
        float wrong_dt = TL_PHYSICS_DT * 2.f;
        std::memcpy(&bad[20], &wrong_dt, sizeof(wrong_dt));
        ExpectRejects(bad, "wrong dt rejected");
    }
    {
        std::vector<unsigned char> bad = BuildValidScene();
        // beam record starts after header (36) + 2 nodes (40): endpoint a at 76
        uint32_t out_of_range = 7;
        std::memcpy(&bad[76], &out_of_range, sizeof(out_of_range));
        ExpectRejects(bad, "out-of-range endpoint rejected");
    }
    {
        std::vector<unsigned char> bad = BuildValidScene();
        uint32_t self = 1;
        std::memcpy(&bad[76], &self, sizeof(self));  // node_a = 1 == node_b
        ExpectRejects(bad, "self-referential beam rejected");
    }
    {
        std::vector<unsigned char> bad = BuildValidScene();
        float negative_mass = -1.f;
        std::memcpy(&bad[48], &negative_mass, sizeof(negative_mass));  // node 0 mass at 36+12
        ExpectRejects(bad, "non-positive mass rejected");
    }
    {
        tlscene::Scene scene;
        std::string error;
        Check(!tlscene::Load("tlscene_test_does_not_exist.bin", scene, error) && !error.empty(),
              "missing file rejected");
    }

    if (g_failures == 0)
        std::printf("tlscene loader: PASS\n");
    return g_failures == 0 ? 0 : 1;
}
