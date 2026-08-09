#include "PhysicsStepScheduler.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>

namespace {

int Fail(const char* message)
{
    std::fprintf(stderr, "physics step scheduler contract failed: %s\n", message);
    return 1;
}

uint32_t Bits(float value)
{
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

uint32_t NextRandom(uint32_t& state)
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

RoR::PhysicsStepSchedule LegacySchedule(float frame_dt, float speed, float remainder)
{
    RoR::PhysicsStepSchedule result;
    float scaled_dt = std::min(frame_dt, 1.0f / 20.0f);
    scaled_dt *= speed;
    scaled_dt += remainder;
    result.steps = static_cast<int>(scaled_dt / PHYSICS_DT);
    result.requested_steps = scaled_dt / PHYSICS_DT;
    if (result.steps == 0)
    {
        result.remainder = scaled_dt;
        return result;
    }
    result.remainder = scaled_dt - (result.steps * PHYSICS_DT);
    result.simulation_dt = PHYSICS_DT * result.steps;
    return result;
}

} // namespace

int main()
{
    static_assert(RoR::MAX_PHYSICS_STEPS_PER_FRAME == 1000,
        "the ceiling preserves the existing 10x UI range");
    static_assert(PHYSICS_DT == 0.0005f,
        "the scheduler must never redefine the solver timestep");

    // Prove that the helper is bit-for-bit the former ActorManager arithmetic
    // whenever the new ceiling is not reached.
    uint32_t random_state = 0x49a13f27u;
    for (int sample = 0; sample < 100000; ++sample)
    {
        const float frame_dt = static_cast<float>(NextRandom(random_state) & 0xffffu) / 1000000.f;
        const float speed = static_cast<float>(NextRandom(random_state) % 10001u) / 1000.f;
        const float remainder = static_cast<float>(NextRandom(random_state) % 500u) / 1000000.f;
        const RoR::PhysicsStepSchedule expected = LegacySchedule(frame_dt, speed, remainder);
        if (expected.requested_steps > static_cast<float>(RoR::MAX_PHYSICS_STEPS_PER_FRAME))
            continue;
        const RoR::PhysicsStepSchedule actual = RoR::SchedulePhysicsSteps(frame_dt, speed, remainder);
        if (expected.steps != actual.steps ||
            Bits(expected.remainder) != Bits(actual.remainder) ||
            Bits(expected.simulation_dt) != Bits(actual.simulation_dt) || actual.limited)
        {
            return Fail("below-limit scheduling changed from ActorManager's original arithmetic");
        }
    }

    const RoR::PhysicsStepSchedule ui_max = RoR::SchedulePhysicsSteps(0.05f, 10.f, 0.f);
    if (ui_max.limited || ui_max.steps > RoR::MAX_PHYSICS_STEPS_PER_FRAME)
        return Fail("the existing 10x UI range must remain uncapped");

    const RoR::PhysicsStepSchedule limited = RoR::SchedulePhysicsSteps(0.05f, 20.f, 0.00025f);
    if (!limited.limited || limited.steps != RoR::MAX_PHYSICS_STEPS_PER_FRAME ||
        limited.remainder != 0.f || limited.simulation_dt != 0.5f ||
        limited.requested_steps <= static_cast<float>(limited.steps))
    {
        return Fail("over-limit scheduling must run 1,000 fixed steps and discard excess time");
    }

    const RoR::PhysicsStepSchedule infinite = RoR::SchedulePhysicsSteps(
        0.05f, std::numeric_limits<float>::infinity(), 0.f);
    if (!infinite.limited || infinite.steps != RoR::MAX_PHYSICS_STEPS_PER_FRAME ||
        infinite.remainder != 0.f)
    {
        return Fail("non-finite fast-forward input must be bounded without an integer conversion");
    }

    const RoR::PhysicsStepSchedule fractional = RoR::SchedulePhysicsSteps(0.0001f, 1.f, 0.0002f);
    const RoR::PhysicsStepSchedule fractional_legacy = LegacySchedule(0.0001f, 1.f, 0.0002f);
    if (fractional.steps != 0 || Bits(fractional.remainder) != Bits(fractional_legacy.remainder))
        return Fail("substep fractional time must carry into the next frame");

    return 0;
}
