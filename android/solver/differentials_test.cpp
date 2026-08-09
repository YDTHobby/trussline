#include "Differentials.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

bool NearlyEqual(float lhs, float rhs, float tolerance = 0.001f)
{
    return std::fabs(lhs - rhs) <= tolerance;
}

int Fail(const char* message)
{
    std::fprintf(stderr, "differential contract failed: %s\n", message);
    return 1;
}

uint32_t NextRandom(uint32_t& state)
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

float NextFinite(uint32_t& state)
{
    return (static_cast<int>(NextRandom(state) & 0xffffu) - 32768) * 0.03125f;
}

bool SameBits(float lhs, float rhs)
{
    uint32_t lhs_bits = 0;
    uint32_t rhs_bits = 0;
    std::memcpy(&lhs_bits, &lhs, sizeof(lhs_bits));
    std::memcpy(&rhs_bits, &rhs, sizeof(rhs_bits));
    return lhs_bits == rhs_bits;
}

void ReferenceOpen(RoR::DifferentialData& data)
{
    data.out_torque[0] = data.out_torque[1] = data.in_torque;
    const float sum_of_vel = std::fabs(data.speed[0]) + std::fabs(data.speed[1]);
    const float min_of_vel = std::min(std::fabs(data.speed[0]), std::fabs(data.speed[1]));
    const float power_ratio = min_of_vel > 1.0f ? std::fabs(data.speed[0]) / sum_of_vel : 0.5f;
    data.out_torque[0] *= std::max(std::min(0.0f + power_ratio, 0.9f), 0.1f);
    data.out_torque[1] *= std::max(std::min(1.0f - power_ratio, 0.9f), 0.1f);
}

void ReferenceViscous(RoR::DifferentialData& data)
{
    const float torsion_damp = 10000.0f;
    const float delta_speed = data.speed[0] - data.speed[1];
    data.out_torque[0] = data.out_torque[1] = data.in_torque / 2.0f;
    data.out_torque[0] -= delta_speed * torsion_damp;
    data.out_torque[1] += delta_speed * torsion_damp;
}

void ReferenceLocked(RoR::DifferentialData& data)
{
    const float torsion_rate = 1000000.0f;
    const float torsion_damp = torsion_rate / 100.0f;
    const float delta_speed = data.speed[0] - data.speed[1];
    data.out_torque[0] = data.out_torque[1] = data.in_torque / 2.0f;
    data.delta_rotation += delta_speed * data.dt;
    data.out_torque[0] -= data.delta_rotation * torsion_rate;
    data.out_torque[0] -= delta_speed * torsion_damp;
    data.out_torque[1] += data.delta_rotation * torsion_rate;
    data.out_torque[1] += delta_speed * torsion_damp;
}

} // namespace

int main()
{
    RoR::DifferentialData data = {{4.0f, 2.0f}, 0.0f, {0.0f, 0.0f}, 200.0f, 0.0005f};
    RoR::Differential::CalcSeparateDiff(data);
    if (data.out_torque[0] != 100.0f || data.out_torque[1] != 100.0f)
        return Fail("split torque changed");

    data.out_torque[0] = data.out_torque[1] = 0.0f;
    RoR::Differential::CalcOpenDiff(data);
    if (!NearlyEqual(data.out_torque[0], 133.33333f) || !NearlyEqual(data.out_torque[1], 66.66667f))
        return Fail("open differential power ratio changed");

    data.speed[0] = 1.25f;
    data.speed[1] = 1.0f;
    RoR::Differential::CalcViscousDiff(data);
    if (data.out_torque[0] != -2400.0f || data.out_torque[1] != 2600.0f)
        return Fail("viscous damping changed");

    data.delta_rotation = 0.0f;
    RoR::Differential::CalcLockedDiff(data);
    if (data.delta_rotation != 0.000125f || data.out_torque[0] != -2525.0f || data.out_torque[1] != 2725.0f)
        return Fail("locked torsion integration changed");

    RoR::Differential dispatch;
    dispatch.AddDifferentialType(RoR::OPEN_DIFF);
    data.speed[0] = 4.0f;
    data.speed[1] = 2.0f;
    data.out_torque[0] = data.out_torque[1] = 0.0f;
    dispatch.CalcAxleTorque(data);
    if (!NearlyEqual(data.out_torque[0], 133.33333f) || !NearlyEqual(data.out_torque[1], 66.66667f))
        return Fail("dispatcher no longer selects the active differential");

    RoR::Differential empty;
    data.out_torque[0] = 17.0f;
    data.out_torque[1] = -9.0f;
    empty.CalcAxleTorque(data);
    if (data.out_torque[0] != 17.0f || data.out_torque[1] != -9.0f)
        return Fail("empty dispatcher must leave torque unchanged");

    // The reference functions preserve the original expression order and the
    // audited renderer Clamp implementation. Catch accidental algebra changes
    // in the extracted production source on both MSVC and NDK Clang.
    uint32_t random_state = 0x41d1ffu;
    for (int i = 0; i < 100000; ++i)
    {
        RoR::DifferentialData candidate = {{NextFinite(random_state), NextFinite(random_state)},
            NextFinite(random_state), {0.0f, 0.0f}, NextFinite(random_state), 0.0005f};
        RoR::DifferentialData reference = candidate;
        RoR::Differential::CalcOpenDiff(candidate);
        ReferenceOpen(reference);
        if (!SameBits(candidate.out_torque[0], reference.out_torque[0]) ||
            !SameBits(candidate.out_torque[1], reference.out_torque[1]))
            return Fail("open differential expression order changed");

        candidate = reference = RoR::DifferentialData{{NextFinite(random_state), NextFinite(random_state)},
            NextFinite(random_state), {0.0f, 0.0f}, NextFinite(random_state), 0.0005f};
        RoR::Differential::CalcViscousDiff(candidate);
        ReferenceViscous(reference);
        if (!SameBits(candidate.out_torque[0], reference.out_torque[0]) ||
            !SameBits(candidate.out_torque[1], reference.out_torque[1]))
            return Fail("viscous differential expression order changed");

        candidate = reference = RoR::DifferentialData{{NextFinite(random_state), NextFinite(random_state)},
            NextFinite(random_state), {0.0f, 0.0f}, NextFinite(random_state), 0.0005f};
        RoR::Differential::CalcLockedDiff(candidate);
        ReferenceLocked(reference);
        if (!SameBits(candidate.delta_rotation, reference.delta_rotation) ||
            !SameBits(candidate.out_torque[0], reference.out_torque[0]) ||
            !SameBits(candidate.out_torque[1], reference.out_torque[1]))
            return Fail("locked differential expression order changed");
    }

    return 0;
}
