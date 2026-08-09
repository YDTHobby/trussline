/*
    This source file is part of Trussline.

    Trussline is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.
*/

#pragma once

#include "SimConstants.h"

#include <algorithm>
#include <cmath>

namespace RoR {

// The ordinary 50 ms wall-time clamp produces at most 100 steps at 1x.
// Keeping 1,000 preserves the complete 0.1x-10x UI range while bounding the
// otherwise-unbounded keyboard fast-forward path. This limits scheduling only;
// every executed step remains the unchanged PHYSICS_DT.
static const int MAX_PHYSICS_STEPS_PER_FRAME = 1000;

struct PhysicsStepSchedule
{
    int   steps = 0;
    float remainder = 0.f;
    float simulation_dt = 0.f;
    float requested_steps = 0.f;
    bool  limited = false;
};

inline PhysicsStepSchedule SchedulePhysicsSteps(
    float frame_dt, float simulation_speed, float previous_remainder)
{
    PhysicsStepSchedule result;

    // Preserve ActorManager's existing operation order below the ceiling.
    float scaled_dt = std::min(frame_dt, 1.0f / 20.0f);
    scaled_dt *= simulation_speed;
    scaled_dt += previous_remainder;

    result.requested_steps = scaled_dt / PHYSICS_DT;
    if (!std::isfinite(result.requested_steps) ||
        result.requested_steps > static_cast<float>(MAX_PHYSICS_STEPS_PER_FRAME))
    {
        result.steps = MAX_PHYSICS_STEPS_PER_FRAME;
        result.remainder = 0.f;
        result.simulation_dt = PHYSICS_DT * result.steps;
        result.limited = true;
        return result;
    }

    result.steps = static_cast<int>(result.requested_steps);
    if (result.steps <= 0)
    {
        result.steps = 0;
        result.remainder = scaled_dt;
        return result;
    }

    result.remainder = scaled_dt - (result.steps * PHYSICS_DT);
    result.simulation_dt = PHYSICS_DT * result.steps;
    return result;
}

} // namespace RoR
