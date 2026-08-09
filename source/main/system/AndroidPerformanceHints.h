/*
    This source file is part of Trussline

    Trussline is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.
*/

#pragma once

#include <cstdint>

namespace RoR {

// These functions are called only by the dedicated Android physics worker.
// The implementation deliberately resolves post-minSdk platform APIs at
// runtime so the app remains loadable on Android 10/11 devices.
void AndroidConfigurePhysicsThread();
void AndroidReportPhysicsWorkDuration(std::int64_t duration_ns);
void AndroidShutdownPhysicsThread();

/// Mirrors `AThermalStatus` without leaking the NDK header into shared code.
/// Ordered by severity, so callers can compare with `>=`.
enum class AndroidThermalLevel
{
    NONE = 0,
    LIGHT,
    MODERATE,
    SEVERE,
    CRITICAL,
    EMERGENCY,
    SHUTDOWN,
    UNKNOWN, //!< No thermal manager, or the platform reported an error.
};

/// Last status delivered by the platform thermal listener registered in V-92.
/// Safe to call from any thread; returns UNKNOWN on non-Android builds and on
/// devices where the thermal manager could not be acquired.
AndroidThermalLevel AndroidGetThermalLevel();

} // namespace RoR
