/*
    This source file is part of Trussline

    Trussline is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.
*/

#include "AndroidPerformanceHints.h"

#include <android/log.h>
#include <android/performance_hint.h>
#include <android/thermal.h>
#include <dlfcn.h>
#include <errno.h>
#include <sched.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace RoR {
namespace {

const char* LOG_TAG = "Trussline/Physics";

// Published for the renderer's thermal governor (Phase 6.4). The platform
// delivers status changes on its own thread, so this is the handoff point.
std::atomic<int> g_thermal_level{static_cast<int>(AndroidThermalLevel::UNKNOWN)};

AndroidThermalLevel TranslateThermalStatus(AThermalStatus status)
{
    switch (status)
    {
    case ATHERMAL_STATUS_NONE:      return AndroidThermalLevel::NONE;
    case ATHERMAL_STATUS_LIGHT:     return AndroidThermalLevel::LIGHT;
    case ATHERMAL_STATUS_MODERATE:  return AndroidThermalLevel::MODERATE;
    case ATHERMAL_STATUS_SEVERE:    return AndroidThermalLevel::SEVERE;
    case ATHERMAL_STATUS_CRITICAL:  return AndroidThermalLevel::CRITICAL;
    case ATHERMAL_STATUS_EMERGENCY: return AndroidThermalLevel::EMERGENCY;
    case ATHERMAL_STATUS_SHUTDOWN:  return AndroidThermalLevel::SHUTDOWN;
    default:                        return AndroidThermalLevel::UNKNOWN;
    }
}
const std::int64_t INITIAL_TARGET_NS = 33333333LL; // Initial 30 fps budget; tune only from measurements.

typedef APerformanceHintManager* (*GetHintManagerFn)();
typedef APerformanceHintSession* (*CreateHintSessionFn)(
        APerformanceHintManager*, const int32_t*, size_t, int64_t);
typedef int64_t (*GetPreferredRateFn)(APerformanceHintManager*);
typedef int (*ReportActualDurationFn)(APerformanceHintSession*, int64_t);
typedef void (*CloseHintSessionFn)(APerformanceHintSession*);

typedef AThermalManager* (*AcquireThermalManagerFn)();
typedef void (*ReleaseThermalManagerFn)(AThermalManager*);
typedef AThermalStatus (*GetThermalStatusFn)(AThermalManager*);
typedef int (*RegisterThermalListenerFn)(AThermalManager*, AThermal_StatusCallback, void*);
typedef int (*UnregisterThermalListenerFn)(AThermalManager*, AThermal_StatusCallback, void*);

struct PhysicsThreadRuntime
{
    void* android_library = nullptr;
    APerformanceHintSession* hint_session = nullptr;
    ReportActualDurationFn report_duration = nullptr;
    CloseHintSessionFn close_hint_session = nullptr;
    std::int64_t preferred_report_rate_ns = 0;
    std::int64_t last_report_time_ns = 0;
    bool report_status_logged = false;

    AThermalManager* thermal_manager = nullptr;
    ReleaseThermalManagerFn release_thermal_manager = nullptr;
    UnregisterThermalListenerFn unregister_thermal_listener = nullptr;
    bool thermal_listener_registered = false;
};

thread_local PhysicsThreadRuntime g_runtime;

template <typename FunctionType>
FunctionType LoadFunction(void* library, const char* name)
{
    return reinterpret_cast<FunctionType>(dlsym(library, name));
}

long long ReadPositiveInteger(const std::string& path)
{
    std::ifstream stream(path.c_str());
    long long value = 0;
    if (!(stream >> value) || value <= 0)
    {
        return 0;
    }
    return value;
}

long long ReadCpuCapacity(int cpu)
{
    std::ostringstream path;
    path << "/sys/devices/system/cpu/cpu" << cpu << "/cpu_capacity";
    long long capacity = ReadPositiveInteger(path.str());
    if (capacity > 0)
    {
        return capacity;
    }

    path.str(std::string());
    path.clear();
    path << "/sys/devices/system/cpu/cpu" << cpu << "/cpufreq/cpuinfo_max_freq";
    return ReadPositiveInteger(path.str());
}

std::string CpuListString(const cpu_set_t& mask)
{
    std::ostringstream result;
    bool first = true;
    for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu)
    {
        if (CPU_ISSET(cpu, &mask))
        {
            if (!first)
            {
                result << ',';
            }
            result << cpu;
            first = false;
        }
    }
    return first ? std::string("none") : result.str();
}

void ConfigureAffinity(pid_t tid)
{
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    if (sched_getaffinity(0, sizeof(allowed), &allowed) != 0)
    {
        __android_log_print(ANDROID_LOG_WARN, LOG_TAG,
                "tid=%d could not read CPU affinity: errno=%d", tid, errno);
        return;
    }

    long long maximum_capacity = 0;
    std::vector<int> selected_cpus;
    std::ostringstream capacities;
    bool first_capacity = true;
    for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu)
    {
        if (!CPU_ISSET(cpu, &allowed))
        {
            continue;
        }

        const long long capacity = ReadCpuCapacity(cpu);
        if (!first_capacity)
        {
            capacities << ',';
        }
        capacities << cpu << ':' << capacity;
        first_capacity = false;

        if (capacity > maximum_capacity)
        {
            maximum_capacity = capacity;
            selected_cpus.clear();
            selected_cpus.push_back(cpu);
        }
        else if (capacity == maximum_capacity && capacity > 0)
        {
            selected_cpus.push_back(cpu);
        }
    }

    if (maximum_capacity <= 0 || selected_cpus.empty())
    {
        __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
                "tid=%d affinity unchanged; allowed=%s capacity metadata unavailable",
                tid, CpuListString(allowed).c_str());
        return;
    }

    cpu_set_t preferred;
    CPU_ZERO(&preferred);
    for (int cpu: selected_cpus)
    {
        CPU_SET(cpu, &preferred);
    }

    const std::string allowed_string = CpuListString(allowed);
    const std::string preferred_string = CpuListString(preferred);
    if (sched_setaffinity(0, sizeof(preferred), &preferred) != 0)
    {
        __android_log_print(ANDROID_LOG_WARN, LOG_TAG,
                "tid=%d big-core affinity failed: allowed=%s preferred=%s capacities=%s errno=%d",
                tid, allowed_string.c_str(), preferred_string.c_str(), capacities.str().c_str(), errno);
        return;
    }

    __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
            "tid=%d big-core affinity active: allowed=%s selected=%s capacities=%s",
            tid, allowed_string.c_str(), preferred_string.c_str(), capacities.str().c_str());
}

const char* ThermalStatusName(AThermalStatus status)
{
    switch (status)
    {
    case ATHERMAL_STATUS_NONE: return "none";
    case ATHERMAL_STATUS_LIGHT: return "light";
    case ATHERMAL_STATUS_MODERATE: return "moderate";
    case ATHERMAL_STATUS_SEVERE: return "severe";
    case ATHERMAL_STATUS_CRITICAL: return "critical";
    case ATHERMAL_STATUS_EMERGENCY: return "emergency";
    case ATHERMAL_STATUS_SHUTDOWN: return "shutdown";
    default: return "error";
    }
}

void OnThermalStatus(void*, AThermalStatus status)
{
    g_thermal_level.store(static_cast<int>(TranslateThermalStatus(status)),
            std::memory_order_relaxed);
    __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
            "thermal status changed: %s (%d)", ThermalStatusName(status), status);
}

void ConfigurePlatformServices(pid_t tid)
{
    g_runtime.android_library = dlopen("libandroid.so", RTLD_NOW | RTLD_LOCAL);
    if (g_runtime.android_library == nullptr)
    {
        __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
                "ADPF/thermal services unavailable: libandroid.so could not be opened");
        return;
    }

    const GetHintManagerFn get_hint_manager = LoadFunction<GetHintManagerFn>(
            g_runtime.android_library, "APerformanceHint_getManager");
    const CreateHintSessionFn create_hint_session = LoadFunction<CreateHintSessionFn>(
            g_runtime.android_library, "APerformanceHint_createSession");
    const GetPreferredRateFn get_preferred_rate = LoadFunction<GetPreferredRateFn>(
            g_runtime.android_library, "APerformanceHint_getPreferredUpdateRateNanos");
    g_runtime.report_duration = LoadFunction<ReportActualDurationFn>(
            g_runtime.android_library, "APerformanceHint_reportActualWorkDuration");
    g_runtime.close_hint_session = LoadFunction<CloseHintSessionFn>(
            g_runtime.android_library, "APerformanceHint_closeSession");

    const bool hint_api_available = get_hint_manager && create_hint_session && get_preferred_rate &&
            g_runtime.report_duration && g_runtime.close_hint_session;
    APerformanceHintManager* hint_manager = nullptr;
    if (hint_api_available)
    {
        hint_manager = get_hint_manager();
        if (hint_manager != nullptr)
        {
            const int32_t thread_id = static_cast<int32_t>(tid);
            g_runtime.hint_session = create_hint_session(
                    hint_manager, &thread_id, 1, INITIAL_TARGET_NS);
            g_runtime.preferred_report_rate_ns = std::max<std::int64_t>(
                    get_preferred_rate(hint_manager), 0);
        }
    }

    if (g_runtime.hint_session != nullptr)
    {
        __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
                "ADPF hint session active: tid=%d target_ns=%lld preferred_report_ns=%lld",
                tid, static_cast<long long>(INITIAL_TARGET_NS),
                static_cast<long long>(g_runtime.preferred_report_rate_ns));
    }
    else
    {
        const char* reason = !hint_api_available ? "native API symbols missing" :
                (hint_manager == nullptr ? "manager unsupported by device" : "session creation rejected");
        __android_log_print(ANDROID_LOG_INFO, LOG_TAG, "ADPF hint session unavailable: %s", reason);
        g_runtime.report_duration = nullptr;
    }

    const AcquireThermalManagerFn acquire_thermal = LoadFunction<AcquireThermalManagerFn>(
            g_runtime.android_library, "AThermal_acquireManager");
    g_runtime.release_thermal_manager = LoadFunction<ReleaseThermalManagerFn>(
            g_runtime.android_library, "AThermal_releaseManager");
    const GetThermalStatusFn get_thermal_status = LoadFunction<GetThermalStatusFn>(
            g_runtime.android_library, "AThermal_getCurrentThermalStatus");
    const RegisterThermalListenerFn register_thermal = LoadFunction<RegisterThermalListenerFn>(
            g_runtime.android_library, "AThermal_registerThermalStatusListener");
    g_runtime.unregister_thermal_listener = LoadFunction<UnregisterThermalListenerFn>(
            g_runtime.android_library, "AThermal_unregisterThermalStatusListener");

    if (acquire_thermal && g_runtime.release_thermal_manager && get_thermal_status &&
            register_thermal && g_runtime.unregister_thermal_listener)
    {
        g_runtime.thermal_manager = acquire_thermal();
        if (g_runtime.thermal_manager != nullptr)
        {
            const AThermalStatus initial_status = get_thermal_status(g_runtime.thermal_manager);
            g_thermal_level.store(static_cast<int>(TranslateThermalStatus(initial_status)),
                    std::memory_order_relaxed);
            const int result = register_thermal(
                    g_runtime.thermal_manager, OnThermalStatus, &g_runtime);
            g_runtime.thermal_listener_registered = (result == 0);
            __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
                    "thermal listener %s: initial=%s (%d), result=%d",
                    result == 0 ? "active" : "failed", ThermalStatusName(initial_status),
                    initial_status, result);
        }
    }

    if (g_runtime.thermal_manager == nullptr)
    {
        __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
                "thermal status service unavailable on this device/runtime");
    }
}

std::int64_t MonotonicTimeNanos()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
}

} // namespace

void AndroidConfigurePhysicsThread()
{
    prctl(PR_SET_NAME, "TrussPhysics", 0, 0, 0);
    const pid_t tid = static_cast<pid_t>(syscall(__NR_gettid));
    ConfigureAffinity(tid);
    ConfigurePlatformServices(tid);
}

void AndroidReportPhysicsWorkDuration(std::int64_t duration_ns)
{
    if (g_runtime.hint_session == nullptr || g_runtime.report_duration == nullptr || duration_ns <= 0)
    {
        return;
    }

    const std::int64_t now_ns = MonotonicTimeNanos();
    if (g_runtime.last_report_time_ns != 0 && g_runtime.preferred_report_rate_ns > 0 &&
            now_ns - g_runtime.last_report_time_ns < g_runtime.preferred_report_rate_ns)
    {
        return;
    }

    const int result = g_runtime.report_duration(g_runtime.hint_session, duration_ns);
    g_runtime.last_report_time_ns = now_ns;
    if (!g_runtime.report_status_logged)
    {
        __android_log_print(result == 0 ? ANDROID_LOG_INFO : ANDROID_LOG_WARN, LOG_TAG,
                "ADPF first work-duration report: actual_ns=%lld result=%d",
                static_cast<long long>(duration_ns), result);
        g_runtime.report_status_logged = true;
    }
}

void AndroidShutdownPhysicsThread()
{
    if (g_runtime.thermal_listener_registered && g_runtime.unregister_thermal_listener)
    {
        g_runtime.unregister_thermal_listener(
                g_runtime.thermal_manager, OnThermalStatus, &g_runtime);
    }
    if (g_runtime.thermal_manager && g_runtime.release_thermal_manager)
    {
        g_runtime.release_thermal_manager(g_runtime.thermal_manager);
    }
    if (g_runtime.hint_session && g_runtime.close_hint_session)
    {
        g_runtime.close_hint_session(g_runtime.hint_session);
    }
    if (g_runtime.android_library)
    {
        dlclose(g_runtime.android_library);
    }
    g_runtime = PhysicsThreadRuntime();
    g_thermal_level.store(static_cast<int>(AndroidThermalLevel::UNKNOWN),
            std::memory_order_relaxed);
}

AndroidThermalLevel AndroidGetThermalLevel()
{
    return static_cast<AndroidThermalLevel>(g_thermal_level.load(std::memory_order_relaxed));
}

} // namespace RoR
