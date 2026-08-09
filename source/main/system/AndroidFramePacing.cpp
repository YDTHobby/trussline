/*
    This source file is part of Trussline, a fork of Rigs of Rods.

    Trussline is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.

    Trussline is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
*/

/// @file
/// @brief AGDK Frame Pacing adapter for OGRE's Android Vulkan swapchain.
///
/// OGRE owns the Vulkan device, queue and swapchain while GameActivity owns the
/// JVM/activity. Keeping the bridge here avoids either subsystem depending on
/// the other's implementation types. A bare Android CMake build deliberately
/// compiles the same symbols as no-op/direct-present fallbacks.

#ifdef __ANDROID__

#include "AndroidFramePacing.h"
#include "AndroidMain.h"

#include <android/log.h>

#include <algorithm>
#include <atomic>

#ifdef ROR_HAVE_GAME_ACTIVITY
#    include <game-activity/native_app_glue/android_native_app_glue.h>
#endif

#ifdef ROR_HAVE_SWAPPY
#    include <swappy/swappyVk.h>
#endif

namespace {

const char* const LOG_TAG = "Trussline/Swappy";
const uint64_t TARGET_FRAME_DURATION_NS = 33333333u; // Locked 30 fps target.

#if defined(ROR_HAVE_SWAPPY)
std::atomic<int64_t> g_latest_cpu_time_ns{0};
std::atomic<int64_t> g_latest_gpu_time_ns{0};

void RecordSwappyTiming(void*, int64_t cpu_time_ns, int64_t gpu_time_ns)
{
    if (cpu_time_ns > 0 && cpu_time_ns < 1000000000ll)
        g_latest_cpu_time_ns.store(cpu_time_ns, std::memory_order_relaxed);
    if (gpu_time_ns > 0 && gpu_time_ns < 1000000000ll)
        g_latest_gpu_time_ns.store(gpu_time_ns, std::memory_order_relaxed);

#ifndef NDEBUG
    static uint32_t sample_count = 0u;
    static int64_t cpu_sum_ns = 0;
    static int64_t gpu_sum_ns = 0;
    static int64_t cpu_max_ns = 0;
    static int64_t gpu_max_ns = 0;

    ++sample_count;
    cpu_sum_ns += cpu_time_ns;
    gpu_sum_ns += gpu_time_ns;
    cpu_max_ns = std::max(cpu_max_ns, cpu_time_ns);
    gpu_max_ns = std::max(gpu_max_ns, gpu_time_ns);
    if (sample_count >= 300u)
    {
        __android_log_print(ANDROID_LOG_INFO, "Trussline/SwappyTiming",
                "samples=%u cpu_avg=%.3fms cpu_max=%.3fms gpu_avg=%.3fms gpu_max=%.3fms",
                sample_count, static_cast<double>(cpu_sum_ns) / sample_count / 1000000.0,
                static_cast<double>(cpu_max_ns) / 1000000.0,
                static_cast<double>(gpu_sum_ns) / sample_count / 1000000.0,
                static_cast<double>(gpu_max_ns) / 1000000.0);
        sample_count = 0u;
        cpu_sum_ns = 0;
        gpu_sum_ns = 0;
        cpu_max_ns = 0;
        gpu_max_ns = 0;
    }
#endif
}

SwappyTracer g_swappy_tracer = {
    nullptr, RecordSwappyTiming, nullptr, nullptr, nullptr, nullptr, nullptr};
bool g_swappy_tracer_injected = false;
#endif

// Live swapchain/device pair, so the target interval can be retargeted after
// initialization. Written on the render thread during (re)initialization and
// read on the render thread from the frame loop - no cross-thread access.
VkDevice g_paced_device = VK_NULL_HANDLE;
VkSwapchainKHR g_paced_swapchain = VK_NULL_HANDLE;
uint64_t g_current_interval_ns = 0u;

bool IsSwappyEnabled(VkSwapchainKHR swapchain)
{
#if defined(ROR_HAVE_SWAPPY) && defined(ROR_HAVE_GAME_ACTIVITY)
    bool enabled = false;
    return SwappyVk_isEnabled(swapchain, &enabled) && enabled;
#else
    (void)swapchain;
    return false;
#endif
}

} // namespace

extern "C" void TrusslineSwappyDetermineDeviceExtensions(
        VkPhysicalDevice physical_device, uint32_t available_extension_count,
        VkExtensionProperties* available_extensions, uint32_t* required_extension_count,
        char** required_extensions)
{
#ifdef ROR_HAVE_SWAPPY
    SwappyVk_determineDeviceExtensions(
            physical_device, available_extension_count, available_extensions,
            required_extension_count, required_extensions);
#else
    (void)physical_device;
    (void)available_extension_count;
    (void)available_extensions;
    (void)required_extensions;
    if (required_extension_count != nullptr)
        *required_extension_count = 0u;
#endif
}

extern "C" void TrusslineSwappySetQueueFamilyIndex(
        VkDevice device, VkQueue queue, uint32_t queue_family_index)
{
#ifdef ROR_HAVE_SWAPPY
    SwappyVk_setQueueFamilyIndex(device, queue, queue_family_index);
#else
    (void)device;
    (void)queue;
    (void)queue_family_index;
#endif
}

extern "C" bool TrusslineSwappyInitSwapchain(
        VkPhysicalDevice physical_device, VkDevice device, VkSwapchainKHR swapchain,
        ANativeWindow* window, uint64_t* refresh_duration_ns)
{
#if defined(ROR_HAVE_SWAPPY) && defined(ROR_HAVE_GAME_ACTIVITY)
    android_app* app = RoR::AndroidGetApp();
    if (app == nullptr || app->activity == nullptr || app->activity->vm == nullptr ||
        app->activity->javaGameActivity == nullptr || window == nullptr)
    {
        __android_log_print(ANDROID_LOG_WARN, LOG_TAG,
                "GameActivity/JVM/window unavailable; using direct Vulkan present");
        return false;
    }

    JNIEnv* env = nullptr;
    bool attached_current_thread = false;
    const jint get_env_result = app->activity->vm->GetEnv(
            reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (get_env_result == JNI_EDETACHED)
    {
        if (app->activity->vm->AttachCurrentThread(&env, nullptr) != JNI_OK)
        {
            __android_log_print(ANDROID_LOG_ERROR, LOG_TAG,
                    "Could not attach the render thread to the JVM; using direct present");
            return false;
        }
        attached_current_thread = true;
    }
    else if (get_env_result != JNI_OK)
    {
        __android_log_print(ANDROID_LOG_ERROR, LOG_TAG,
                "Could not acquire a render-thread JNIEnv; using direct present");
        return false;
    }

    uint64_t refresh_duration = 0u;
    const bool initialized = SwappyVk_initAndGetRefreshCycleDuration(
            env, app->activity->javaGameActivity, physical_device, device, swapchain,
            &refresh_duration);
    if (initialized)
    {
        // A recreated swapchain must not inherit the previous surface's last
        // timing sample. DRS treats a valid sample as current evidence, so a
        // stale full-resolution result could otherwise immediately step a new
        // swapchain down before Swappy has measured it.
        g_latest_cpu_time_ns.store(0, std::memory_order_relaxed);
        g_latest_gpu_time_ns.store(0, std::memory_order_relaxed);
        SwappyVk_setWindow(device, swapchain, window);
        SwappyVk_setAutoSwapInterval(false);
        SwappyVk_setAutoPipelineMode(false);
        SwappyVk_setSwapIntervalNS(device, swapchain, TARGET_FRAME_DURATION_NS);
        g_paced_device = device;
        g_paced_swapchain = swapchain;
        g_current_interval_ns = TARGET_FRAME_DURATION_NS;
        if (!g_swappy_tracer_injected)
        {
            SwappyVk_injectTracer(&g_swappy_tracer);
            g_swappy_tracer_injected = true;
        }
#ifndef NDEBUG
        SwappyVk_enableStats(swapchain, true);
#endif
        if (refresh_duration_ns != nullptr)
            *refresh_duration_ns = refresh_duration;

        __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
                "initialized refresh=%llu ns target=%llu ns stats=%s",
                static_cast<unsigned long long>(refresh_duration),
                static_cast<unsigned long long>(TARGET_FRAME_DURATION_NS),
#ifndef NDEBUG
                "requested");
#else
                "disabled");
#endif
    }
    else
    {
        __android_log_print(ANDROID_LOG_WARN, LOG_TAG,
                "initialization declined by AGDK; using direct Vulkan present");
    }

    if (attached_current_thread)
        app->activity->vm->DetachCurrentThread();
    return initialized;
#else
    (void)physical_device;
    (void)device;
    (void)swapchain;
    (void)window;
    (void)refresh_duration_ns;
    return false;
#endif
}

extern "C" void TrusslineSwappyRecordFrameStart(
        VkQueue queue, VkSwapchainKHR swapchain, uint32_t image_index)
{
#ifdef ROR_HAVE_SWAPPY
#ifndef NDEBUG
    if (IsSwappyEnabled(swapchain))
        SwappyVk_recordFrameStart(queue, swapchain, image_index);
#else
    (void)queue;
    (void)swapchain;
    (void)image_index;
#endif
#else
    (void)queue;
    (void)swapchain;
    (void)image_index;
#endif
}

extern "C" VkResult TrusslineSwappyQueuePresent(
        VkQueue queue, const VkPresentInfoKHR* present_info,
        PFN_vkQueuePresentKHR direct_present)
{
#ifdef ROR_HAVE_SWAPPY
    if (present_info != nullptr && present_info->swapchainCount > 0u &&
        IsSwappyEnabled(present_info->pSwapchains[0]))
    {
        static bool first_swappy_present_logged = false;
        if (!first_swappy_present_logged)
        {
            __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
                    "first Vulkan present routed through AGDK Frame Pacing");
            first_swappy_present_logged = true;
        }

#ifndef NDEBUG
        static VkSwapchainKHR stats_swapchain = VK_NULL_HANDLE;
        static uint32_t presents_since_stats = 0u;
        if (stats_swapchain != present_info->pSwapchains[0])
        {
            stats_swapchain = present_info->pSwapchains[0];
            presents_since_stats = 0u;
        }
        if (++presents_since_stats >= 300u)
        {
            SwappyStats stats = {};
            SwappyVk_getStats(stats_swapchain, &stats);
            __android_log_print(ANDROID_LOG_INFO, "Trussline/SwappyStats",
                    "total=%llu late=[%llu,%llu,%llu,%llu,%llu,%llu] "
                    "offset=[%llu,%llu,%llu,%llu,%llu,%llu] "
                    "latency=[%llu,%llu,%llu,%llu,%llu,%llu]",
                    static_cast<unsigned long long>(stats.totalFrames),
                    static_cast<unsigned long long>(stats.lateFrames[0]),
                    static_cast<unsigned long long>(stats.lateFrames[1]),
                    static_cast<unsigned long long>(stats.lateFrames[2]),
                    static_cast<unsigned long long>(stats.lateFrames[3]),
                    static_cast<unsigned long long>(stats.lateFrames[4]),
                    static_cast<unsigned long long>(stats.lateFrames[5]),
                    static_cast<unsigned long long>(stats.offsetFromPreviousFrame[0]),
                    static_cast<unsigned long long>(stats.offsetFromPreviousFrame[1]),
                    static_cast<unsigned long long>(stats.offsetFromPreviousFrame[2]),
                    static_cast<unsigned long long>(stats.offsetFromPreviousFrame[3]),
                    static_cast<unsigned long long>(stats.offsetFromPreviousFrame[4]),
                    static_cast<unsigned long long>(stats.offsetFromPreviousFrame[5]),
                    static_cast<unsigned long long>(stats.latencyFrames[0]),
                    static_cast<unsigned long long>(stats.latencyFrames[1]),
                    static_cast<unsigned long long>(stats.latencyFrames[2]),
                    static_cast<unsigned long long>(stats.latencyFrames[3]),
                    static_cast<unsigned long long>(stats.latencyFrames[4]),
                    static_cast<unsigned long long>(stats.latencyFrames[5]));
            presents_since_stats = 0u;
        }
#endif
        return SwappyVk_queuePresent(queue, present_info);
    }
#endif
    return direct_present != nullptr ? direct_present(queue, present_info) : VK_ERROR_DEVICE_LOST;
}

extern "C" void TrusslineSwappyDestroySwapchain(
        VkDevice device, VkSwapchainKHR swapchain)
{
#ifdef ROR_HAVE_SWAPPY
    if (IsSwappyEnabled(swapchain))
        SwappyVk_destroySwapchain(device, swapchain);
    if (swapchain == g_paced_swapchain)
    {
        g_paced_device = VK_NULL_HANDLE;
        g_paced_swapchain = VK_NULL_HANDLE;
        g_current_interval_ns = 0u;
        g_latest_cpu_time_ns.store(0, std::memory_order_relaxed);
        g_latest_gpu_time_ns.store(0, std::memory_order_relaxed);
    }
#else
    (void)device;
    (void)swapchain;
#endif
}

extern "C" bool TrusslineSwappyIsPacing(void)
{
#ifdef ROR_HAVE_SWAPPY
    return g_paced_swapchain != VK_NULL_HANDLE && g_paced_device != VK_NULL_HANDLE;
#else
    return false;
#endif
}

extern "C" bool TrusslineSwappyGetGpuTimeMs(float* out_gpu_time_ms)
{
#ifdef ROR_HAVE_SWAPPY
    if (out_gpu_time_ms == nullptr || !TrusslineSwappyIsPacing())
        return false;

    const int64_t gpu_ns = g_latest_gpu_time_ns.load(std::memory_order_relaxed);
    if (gpu_ns <= 0)
        return false;

    *out_gpu_time_ms = static_cast<float>(gpu_ns) / 1000000.f;
    return true;
#else
    (void)out_gpu_time_ms;
    return false;
#endif
}

extern "C" void TrusslineSwappySetTargetFps(int fps)
{
#ifdef ROR_HAVE_SWAPPY
    if (g_paced_swapchain == VK_NULL_HANDLE || g_paced_device == VK_NULL_HANDLE)
        return;

    // 20 is the battery-saver floor; 120 covers high-refresh panels. Anything
    // outside that, including 0/"unlimited", means the default 30 fps budget.
    const int clamped = (fps >= 20 && fps <= 120) ? fps : 30;
    const uint64_t interval_ns = 1000000000ull / static_cast<uint64_t>(clamped);
    if (interval_ns == g_current_interval_ns)
        return;

    SwappyVk_setSwapIntervalNS(g_paced_device, g_paced_swapchain, interval_ns);
    g_current_interval_ns = interval_ns;
    __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
            "swap interval retargeted to %d fps (%llu ns)", clamped,
            static_cast<unsigned long long>(interval_ns));
#else
    (void)fps;
#endif
}

#endif
