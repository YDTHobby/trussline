// SPDX-License-Identifier: GPL-3.0-or-later

#include "tlscene_loader.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace tlscene
{

namespace
{

const size_t HEADER_BYTES = 8 + 4 + 4 + 4 + 4 + 12;
const size_t NODE_RECORD_BYTES = 12 + 4 + 4;   // tl_vec3 + mass + flags
const size_t BEAM_RECORD_BYTES_V1 = 24;        // endpoints + spring/damping/length + flags
const size_t BEAM_RECORD_BYTES_V2 = 64;        // v1 + bounds/type/deformation/interp fields
const size_t SHOCK_RECORD_BYTES = 72;          // beam index + 16 rate params + flags (v3+)
const size_t HYDRO_RECORD_BYTES = 32;          // beam index + rates/flags/inertia meta (v4+)
const size_t WHEEL_RECORD_BYTES = 236;         // fixed wheel_t simulation inputs (v5+)
static_assert(sizeof(tl_wheel_desc) == WHEEL_RECORD_BYTES,
              "tl_wheel_desc must stay field-for-field compatible with TLSCENE5");

// The file is little-endian and tightly packed; the in-memory structs may be
// padded, so every field is read explicitly rather than fread into a struct.
uint32_t ReadU32(const unsigned char* p)
{
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

float ReadF32(const unsigned char* p)
{
    uint32_t bits = ReadU32(p);
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

bool Fail(std::string& out_error, const std::string& message)
{
    out_error = message;
    return false;
}

} // namespace

bool Load(const std::string& path, Scene& out, std::string& out_error)
{
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (f == NULL)
        return Fail(out_error, "cannot open '" + path + "'");

    std::fseek(f, 0, SEEK_END);
    const long file_size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (file_size < static_cast<long>(HEADER_BYTES))
    {
        std::fclose(f);
        return Fail(out_error, "file smaller than the TLSCENE1 header");
    }

    std::vector<unsigned char> data(static_cast<size_t>(file_size));
    const size_t read = std::fread(data.data(), 1, data.size(), f);
    std::fclose(f);
    if (read != data.size())
        return Fail(out_error, "short read");

    int version = 0;
    if (std::memcmp(data.data(), "TLSCENE1", 8) == 0)
        version = 1;
    else if (std::memcmp(data.data(), "TLSCENE2", 8) == 0)
        version = 2;
    else if (std::memcmp(data.data(), "TLSCENE3", 8) == 0)
        version = 3;
    else if (std::memcmp(data.data(), "TLSCENE4", 8) == 0)
        version = 4;
    else if (std::memcmp(data.data(), "TLSCENE5", 8) == 0)
        version = 5;
    else
        return Fail(out_error, "bad magic (not a TLSCENE1/2/3/4/5 file)");
    const size_t beam_record_bytes =
        version == 1 ? BEAM_RECORD_BYTES_V1 : BEAM_RECORD_BYTES_V2;

    const uint32_t node_count = ReadU32(&data[8]);
    const uint32_t beam_count = ReadU32(&data[12]);
    const uint32_t skipped = ReadU32(&data[16]);
    const float dt = ReadF32(&data[20]);
    const tl_vec3 origin = {ReadF32(&data[24]), ReadF32(&data[28]), ReadF32(&data[32])};

    const size_t fixed_part =
        HEADER_BYTES + static_cast<size_t>(node_count) * NODE_RECORD_BYTES +
        static_cast<size_t>(beam_count) * beam_record_bytes;
    uint32_t shock_count = 0;
    uint32_t hydro_count = 0;
    uint32_t wheel_count = 0;
    size_t expected = fixed_part;
    if (version >= 3)
    {
        if (data.size() < fixed_part + 4)
            return Fail(out_error, "v3 file too small for its shock-count field");
        shock_count = ReadU32(&data[fixed_part]);
        expected = fixed_part + 4 + static_cast<size_t>(shock_count) * SHOCK_RECORD_BYTES;
    }
    if (version >= 4)
    {
        if (data.size() < expected + 4)
            return Fail(out_error, "v4 file too small for its hydro-count field");
        hydro_count = ReadU32(&data[expected]);
        expected += 4 + static_cast<size_t>(hydro_count) * HYDRO_RECORD_BYTES;
    }
    if (version >= 5)
    {
        if (data.size() < expected + 4)
            return Fail(out_error, "v5 file too small for its wheel-count field");
        wheel_count = ReadU32(&data[expected]);
        expected += 4 + static_cast<size_t>(wheel_count) * WHEEL_RECORD_BYTES;
    }
    if (data.size() != expected)
    {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "size mismatch: file %u bytes, header implies %u",
                      static_cast<unsigned>(data.size()), static_cast<unsigned>(expected));
        return Fail(out_error, buf);
    }
    if (node_count == 0)
        return Fail(out_error, "scene has no nodes");
    if (dt != TL_PHYSICS_DT)
        return Fail(out_error, "physics_dt in file does not match TL_PHYSICS_DT");

    Scene scene;
    scene.skipped_inter_actor_beams = skipped;
    scene.physics_dt = dt;
    scene.origin = origin;
    scene.nodes.resize(node_count);
    scene.beams.resize(beam_count);

    size_t offset = HEADER_BYTES;
    for (uint32_t i = 0; i < node_count; ++i)
    {
        tl_node_desc& n = scene.nodes[i];
        n.position.x = ReadF32(&data[offset + 0]);
        n.position.y = ReadF32(&data[offset + 4]);
        n.position.z = ReadF32(&data[offset + 8]);
        n.mass = ReadF32(&data[offset + 12]);
        n.flags = ReadU32(&data[offset + 16]);
        offset += NODE_RECORD_BYTES;

        if (!std::isfinite(n.position.x) || !std::isfinite(n.position.y) ||
            !std::isfinite(n.position.z) || !std::isfinite(n.mass))
            return Fail(out_error, "non-finite node value");
        if (n.mass <= 0.f)
            return Fail(out_error, "non-positive node mass");
    }

    for (uint32_t i = 0; i < beam_count; ++i)
    {
        // Zero-initialize so v1 records leave the deformation fields at zero,
        // which the solver's spawn treats as "use the seed defaults".
        tl_beam_desc b;
        std::memset(&b, 0, sizeof(b));
        b.node_a = ReadU32(&data[offset + 0]);
        b.node_b = ReadU32(&data[offset + 4]);
        b.spring = ReadF32(&data[offset + 8]);
        b.damping = ReadF32(&data[offset + 12]);
        b.length = ReadF32(&data[offset + 16]);
        b.flags = ReadU32(&data[offset + 20]);
        if (version >= 2)
        {
            b.shortbound = ReadF32(&data[offset + 24]);
            b.longbound = ReadF32(&data[offset + 28]);
            b.beam_type = ReadU32(&data[offset + 32]);
            b.maxposstress = ReadF32(&data[offset + 36]);
            b.maxnegstress = ReadF32(&data[offset + 40]);
            b.minmaxposnegstress = ReadF32(&data[offset + 44]);
            b.strength = ReadF32(&data[offset + 48]);
            b.plastic_coef = ReadF32(&data[offset + 52]);
            b.interp_spring = ReadF32(&data[offset + 56]);
            b.interp_damp = ReadF32(&data[offset + 60]);
        }
        offset += beam_record_bytes;

        if (b.node_a >= node_count || b.node_b >= node_count)
            return Fail(out_error, "beam endpoint index out of range");
        if (b.node_a == b.node_b)
            return Fail(out_error, "self-referential beam");
        if (!std::isfinite(b.spring) || !std::isfinite(b.damping) || !std::isfinite(b.length))
            return Fail(out_error, "non-finite beam value");
        if (version >= 2 &&
            (!std::isfinite(b.shortbound) || !std::isfinite(b.longbound) ||
             !std::isfinite(b.maxposstress) || !std::isfinite(b.maxnegstress) ||
             !std::isfinite(b.minmaxposnegstress) || !std::isfinite(b.strength) ||
             !std::isfinite(b.plastic_coef) || !std::isfinite(b.interp_spring) ||
             !std::isfinite(b.interp_damp)))
            return Fail(out_error, "non-finite beam deformation value");
        scene.beams[i] = b;
    }

    if (version >= 3)
    {
        offset += 4; // shock_count, already read
        scene.shocks.resize(shock_count);
        for (uint32_t i = 0; i < shock_count; ++i)
        {
            tl_shock_desc s;
            std::memset(&s, 0, sizeof(s));
            s.beam_index = ReadU32(&data[offset + 0]);
            s.springin = ReadF32(&data[offset + 4]);
            s.dampin = ReadF32(&data[offset + 8]);
            s.sprogin = ReadF32(&data[offset + 12]);
            s.dprogin = ReadF32(&data[offset + 16]);
            s.springout = ReadF32(&data[offset + 20]);
            s.dampout = ReadF32(&data[offset + 24]);
            s.sprogout = ReadF32(&data[offset + 28]);
            s.dprogout = ReadF32(&data[offset + 32]);
            s.splitin = ReadF32(&data[offset + 36]);
            s.dslowin = ReadF32(&data[offset + 40]);
            s.dfastin = ReadF32(&data[offset + 44]);
            s.splitout = ReadF32(&data[offset + 48]);
            s.dslowout = ReadF32(&data[offset + 52]);
            s.dfastout = ReadF32(&data[offset + 56]);
            s.sbd_spring = ReadF32(&data[offset + 60]);
            s.sbd_damp = ReadF32(&data[offset + 64]);
            s.flags = ReadU32(&data[offset + 68]);
            offset += SHOCK_RECORD_BYTES;

            if (s.beam_index >= beam_count)
                return Fail(out_error, "shock beam index out of range");
            if (!std::isfinite(s.springin) || !std::isfinite(s.dampin) ||
                !std::isfinite(s.sprogin) || !std::isfinite(s.dprogin) ||
                !std::isfinite(s.springout) || !std::isfinite(s.dampout) ||
                !std::isfinite(s.sprogout) || !std::isfinite(s.dprogout) ||
                !std::isfinite(s.splitin) || !std::isfinite(s.dslowin) ||
                !std::isfinite(s.dfastin) || !std::isfinite(s.splitout) ||
                !std::isfinite(s.dslowout) || !std::isfinite(s.dfastout) ||
                !std::isfinite(s.sbd_spring) || !std::isfinite(s.sbd_damp))
                return Fail(out_error, "non-finite shock value");
            scene.shocks[i] = s;
        }
    }

    if (version >= 4)
    {
        offset += 4; // hydro_count, already read
        scene.hydros.resize(hydro_count);
        for (uint32_t i = 0; i < hydro_count; ++i)
        {
            tl_hydro_desc h;
            std::memset(&h, 0, sizeof(h));
            h.beam_index = ReadU32(&data[offset + 0]);
            h.ref_length = ReadF32(&data[offset + 4]);
            h.speed = ReadF32(&data[offset + 8]);
            h.flags = ReadU32(&data[offset + 12]);
            h.has_animators = ReadU32(&data[offset + 16]);
            h.inertia_start_delay = ReadF32(&data[offset + 20]);
            h.inertia_stop_delay = ReadF32(&data[offset + 24]);
            h.inertia_has_curves = ReadU32(&data[offset + 28]);
            offset += HYDRO_RECORD_BYTES;

            if (h.beam_index >= beam_count)
                return Fail(out_error, "hydro beam index out of range");
            if (!std::isfinite(h.ref_length) || h.ref_length <= 0.f ||
                !std::isfinite(h.speed) ||
                !std::isfinite(h.inertia_start_delay) || !std::isfinite(h.inertia_stop_delay))
                return Fail(out_error, "invalid hydro value");
            scene.hydros[i] = h;
        }
    }

    if (version >= 5)
    {
        offset += 4; // wheel_count, already read
        scene.wheels.resize(wheel_count);
        for (uint32_t i = 0; i < wheel_count; ++i)
        {
            tl_wheel_desc w;
            std::memset(&w, 0, sizeof(w));
            w.node_count = ReadU32(&data[offset]);
            for (uint32_t n = 0; n < TL_WHEEL_NODE_CAPACITY; ++n)
                w.nodes[n] = ReadU32(&data[offset + 4 + static_cast<size_t>(n) * 4]);
            const size_t tail = offset + 4 + TL_WHEEL_NODE_CAPACITY * 4;
            w.arm_node = ReadU32(&data[tail + 0]);
            w.near_attach_node = ReadU32(&data[tail + 4]);
            w.axis_node_0 = ReadU32(&data[tail + 8]);
            w.axis_node_1 = ReadU32(&data[tail + 12]);
            w.braking = ReadU32(&data[tail + 16]);
            w.propulsion = ReadU32(&data[tail + 20]);
            w.radius = ReadF32(&data[tail + 24]);
            w.mass = ReadF32(&data[tail + 28]);
            offset += WHEEL_RECORD_BYTES;

            if (w.node_count == 0 || w.node_count > TL_WHEEL_NODE_CAPACITY ||
                (w.node_count & 1u) != 0)
                return Fail(out_error, "invalid wheel node count");
            for (uint32_t n = 0; n < w.node_count; ++n)
            {
                if (w.nodes[n] >= node_count)
                    return Fail(out_error, "wheel node index out of range");
            }
            if (w.arm_node >= node_count || w.near_attach_node >= node_count ||
                w.axis_node_0 >= node_count || w.axis_node_1 >= node_count ||
                w.axis_node_0 == w.axis_node_1)
                return Fail(out_error, "wheel attachment node index invalid");
            if (w.braking > TL_WHEEL_BRAKING_FOOT_ONLY ||
                w.propulsion > TL_WHEEL_PROPULSION_BACKWARD)
                return Fail(out_error, "wheel mode value invalid");
            if (!std::isfinite(w.radius) || w.radius <= 0.f ||
                !std::isfinite(w.mass) || w.mass <= 0.f)
                return Fail(out_error, "invalid wheel scalar");
            scene.wheels[i] = w;
        }
    }

    out = scene;  // only replace the caller's scene once fully validated
    out_error.clear();
    return true;
}

} // namespace tlscene
