/*
    This source file is part of Trussline, a fork of Rigs of Rods.

    Trussline is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.
*/

/// @file
/// @brief Narrow Android frame-pacing boundary used by OGRE's Vulkan backend.

#pragma once

#ifdef __ANDROID__

#include <android/native_window.h>
#include <vulkan/vulkan.h>

extern "C" {

void TrusslineSwappyDetermineDeviceExtensions(
        VkPhysicalDevice physical_device, uint32_t available_extension_count,
        VkExtensionProperties* available_extensions, uint32_t* required_extension_count,
        char** required_extensions);

void TrusslineSwappySetQueueFamilyIndex(
        VkDevice device, VkQueue queue, uint32_t queue_family_index);

bool TrusslineSwappyInitSwapchain(
        VkPhysicalDevice physical_device, VkDevice device, VkSwapchainKHR swapchain,
        ANativeWindow* window, uint64_t* refresh_duration_ns);

void TrusslineSwappyRecordFrameStart(
        VkQueue queue, VkSwapchainKHR swapchain, uint32_t image_index);

VkResult TrusslineSwappyQueuePresent(
        VkQueue queue, const VkPresentInfoKHR* present_info,
        PFN_vkQueuePresentKHR direct_present);

void TrusslineSwappyDestroySwapchain(VkDevice device, VkSwapchainKHR swapchain);

/// Retargets the pacer at `fps` (clamped to a sane range; <=0 restores the
/// default 30 fps budget). Without this the interval stayed pinned at 33.33 ms
/// for the process lifetime, so the battery-saver cap and the Phase 6.4 thermal
/// governor's frame-rate lever never actually reached Swappy. Cheap and
/// idempotent - safe to call every frame; only a real change is forwarded.
void TrusslineSwappySetTargetFps(int fps);

/// True while a live swapchain is being paced by Swappy, i.e. the frame rate is
/// already being held to `gfx_fps_limit` by the pacer's present timing. The
/// frame loop's own limiter is a busy-wait, so it must stand down here rather
/// than spin a big core to enforce a cap that is already enforced.
bool TrusslineSwappyIsPacing(void);

/// Latest unpaced GPU work reported by Swappy's tracer, in milliseconds. This
/// excludes the presentation wait and is therefore suitable for dynamic
/// resolution while the visible frame rate is locked. Resolution changes
/// fragment work, not CPU work, so CPU spikes deliberately do not drive this
/// controller. Returns false until a sample arrives or Swappy is unavailable.
bool TrusslineSwappyGetGpuTimeMs(float* out_gpu_time_ms);

}

#endif
