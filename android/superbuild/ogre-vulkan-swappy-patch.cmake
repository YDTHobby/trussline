# Route OGRE 14.5.2's Android Vulkan swapchain through Trussline's narrow
# frame-pacing adapter. OGRE owns Vulkan while GameActivity owns the Java
# activity required by AGDK Frame Pacing, so neither subsystem can initialize
# Swappy correctly on its own.

if(NOT DEFINED OGRE_SRC)
    message(FATAL_ERROR "OGRE_SRC must point at the pinned OGRE source tree.")
endif()

set(_device
    "${OGRE_SRC}/RenderSystems/Vulkan/src/OgreVulkanDevice.cpp")
set(_window
    "${OGRE_SRC}/RenderSystems/Vulkan/src/OgreVulkanWindow.cpp")

foreach(_file IN ITEMS "${_device}" "${_window}")
    if(NOT EXISTS "${_file}")
        message(FATAL_ERROR
            "Cannot patch OGRE Vulkan frame pacing: ${_file} does not exist. "
            "Check the OGRE version pin before updating this patch.")
    endif()
endforeach()

file(READ "${_device}" _device_src)
file(READ "${_window}" _window_src)

if(_device_src MATCHES "TrusslineSwappyDetermineDeviceExtensions" AND
   _window_src MATCHES "TrusslineSwappyQueuePresent")
    message(STATUS "OGRE: Vulkan Swappy adapter patch already present.")
    return()
endif()

set(_device_include_needle [=[#include "OgreVulkanUtils.h"

#define TODO_findRealPresentQueue]=])
set(_device_include_replacement [=[#include "OgreVulkanUtils.h"

#if OGRE_PLATFORM == OGRE_PLATFORM_ANDROID
#include <array>
#include <cstring>

extern "C" void TrusslineSwappyDetermineDeviceExtensions(
    VkPhysicalDevice physicalDevice, uint32_t availableExtensionCount,
    VkExtensionProperties *availableExtensions, uint32_t *requiredExtensionCount,
    char **requiredExtensions );
extern "C" void TrusslineSwappySetQueueFamilyIndex(
    VkDevice device, VkQueue queue, uint32_t queueFamilyIndex );
#endif

#define TODO_findRealPresentQueue]=])

string(REPLACE "${_device_include_needle}" "${_device_include_replacement}"
       _device_patched "${_device_src}")
if(_device_patched STREQUAL _device_src)
    message(FATAL_ERROR
        "Cannot patch OGRE Vulkan frame pacing: device include anchor missing.")
endif()
set(_device_src "${_device_patched}")

set(_extensions_needle [=[        extensions.push_back( VK_KHR_SWAPCHAIN_EXTENSION_NAME );]=])
set(_extensions_replacement [=[#if OGRE_PLATFORM == OGRE_PLATFORM_ANDROID
        // AGDK Frame Pacing may require VK_GOOGLE_display_timing. Ask it before
        // vkCreateDevice and keep returned name storage alive until creation.
        uint32 availableExtensionCount = 0u;
        OGRE_VK_CHECK( vkEnumerateDeviceExtensionProperties(
            mPhysicalDevice, 0, &availableExtensionCount, 0 ) );
        FastArray<VkExtensionProperties> availableExtensions( availableExtensionCount );
        if( availableExtensionCount )
        {
            OGRE_VK_CHECK( vkEnumerateDeviceExtensionProperties(
                mPhysicalDevice, 0, &availableExtensionCount, availableExtensions.data() ) );
        }

        uint32 requiredExtensionCount = 0u;
        TrusslineSwappyDetermineDeviceExtensions(
            mPhysicalDevice, availableExtensionCount, availableExtensions.data(),
            &requiredExtensionCount, 0 );
        std::vector<std::array<char, VK_MAX_EXTENSION_NAME_SIZE> > requiredExtensionNames(
            requiredExtensionCount );
        std::vector<char *> requiredExtensionPtrs( requiredExtensionCount );
        for( uint32 i = 0u; i < requiredExtensionCount; ++i )
            requiredExtensionPtrs[i] = requiredExtensionNames[i].data();
        if( requiredExtensionCount )
        {
            TrusslineSwappyDetermineDeviceExtensions(
                mPhysicalDevice, availableExtensionCount, availableExtensions.data(),
                &requiredExtensionCount, requiredExtensionPtrs.data() );
            for( uint32 i = 0u; i < requiredExtensionCount; ++i )
            {
                bool alreadyEnabled = false;
                for( const char *extension : extensions )
                    alreadyEnabled |= std::strcmp( extension, requiredExtensionPtrs[i] ) == 0;
                if( !alreadyEnabled )
                    extensions.push_back( requiredExtensionPtrs[i] );
            }
        }
#endif

        extensions.push_back( VK_KHR_SWAPCHAIN_EXTENSION_NAME );]=])

string(REPLACE "${_extensions_needle}" "${_extensions_replacement}"
       _device_patched "${_device_src}")
if(_device_patched STREQUAL _device_src)
    message(FATAL_ERROR
        "Cannot patch OGRE Vulkan frame pacing: device-extension anchor missing.")
endif()
set(_device_src "${_device_patched}")

set(_queue_needle [=[        TODO_findRealPresentQueue;
        mPresentQueue = mGraphicsQueue.mQueue;]=])
set(_queue_replacement [=[        TODO_findRealPresentQueue;
        mPresentQueue = mGraphicsQueue.mQueue;
#if OGRE_PLATFORM == OGRE_PLATFORM_ANDROID
        TrusslineSwappySetQueueFamilyIndex(
            mDevice, mPresentQueue, mGraphicsQueue.mFamilyIdx );
#endif]=])

string(REPLACE "${_queue_needle}" "${_queue_replacement}"
       _device_patched "${_device_src}")
if(_device_patched STREQUAL _device_src)
    message(FATAL_ERROR
        "Cannot patch OGRE Vulkan frame pacing: queue-family anchor missing.")
endif()

set(_window_include_needle [=[#define TODO_handleSeparatePresentQueue

namespace Ogre]=])
set(_window_include_replacement [=[#define TODO_handleSeparatePresentQueue

#if OGRE_PLATFORM == OGRE_PLATFORM_ANDROID
extern "C" bool TrusslineSwappyInitSwapchain(
    VkPhysicalDevice physicalDevice, VkDevice device, VkSwapchainKHR swapchain,
    ANativeWindow *window, uint64_t *refreshDurationNs );
extern "C" void TrusslineSwappyRecordFrameStart(
    VkQueue queue, VkSwapchainKHR swapchain, uint32_t imageIndex );
extern "C" VkResult TrusslineSwappyQueuePresent(
    VkQueue queue, const VkPresentInfoKHR *presentInfo,
    PFN_vkQueuePresentKHR directPresent );
extern "C" void TrusslineSwappyDestroySwapchain(
    VkDevice device, VkSwapchainKHR swapchain );
#endif

namespace Ogre]=])

string(REPLACE "${_window_include_needle}" "${_window_include_replacement}"
       _window_patched "${_window_src}")
if(_window_patched STREQUAL _window_src)
    message(FATAL_ERROR
        "Cannot patch OGRE Vulkan frame pacing: window include anchor missing.")
endif()
set(_window_src "${_window_patched}")

set(_create_needle [=[        OGRE_VK_CHECK(vkCreateSwapchainKHR(mDevice->mDevice, &swapchainCreateInfo, 0, &mSwapchain));

        uint32 numSwapchainImages = 0u;]=])
set(_create_replacement [=[        OGRE_VK_CHECK(vkCreateSwapchainKHR(mDevice->mDevice, &swapchainCreateInfo, 0, &mSwapchain));

#if OGRE_PLATFORM == OGRE_PLATFORM_ANDROID
        uint64_t refreshDurationNs = 0u;
        TrusslineSwappyInitSwapchain(
            mDevice->mPhysicalDevice, mDevice->mDevice, mSwapchain,
            reinterpret_cast<ANativeWindow *>( mWindowHandle ), &refreshDurationNs );
#endif

        uint32 numSwapchainImages = 0u;]=])

string(REPLACE "${_create_needle}" "${_create_replacement}"
       _window_patched "${_window_src}")
if(_window_patched STREQUAL _window_src)
    message(FATAL_ERROR
        "Cannot patch OGRE Vulkan frame pacing: swapchain-create anchor missing.")
endif()
set(_window_src "${_window_patched}")

set(_destroy_needle [=[        vkDestroySwapchainKHR(mDevice->mDevice, mSwapchain, 0);]=])
set(_destroy_replacement [=[#if OGRE_PLATFORM == OGRE_PLATFORM_ANDROID
        TrusslineSwappyDestroySwapchain( mDevice->mDevice, mSwapchain );
#endif
        vkDestroySwapchainKHR(mDevice->mDevice, mSwapchain, 0);]=])

string(REPLACE "${_destroy_needle}" "${_destroy_replacement}"
       _window_patched "${_window_src}")
if(_window_patched STREQUAL _window_src)
    message(FATAL_ERROR
        "Cannot patch OGRE Vulkan frame pacing: swapchain-destroy anchor missing.")
endif()
set(_window_src "${_window_patched}")

set(_acquire_needle [=[        mSwapchainStatus = SwapchainAcquired;
        mTexture->_setCurrentImage( mSwapchainImages[imageIdx], imageIdx );]=])
set(_acquire_replacement [=[        mSwapchainStatus = SwapchainAcquired;
        mTexture->_setCurrentImage( mSwapchainImages[imageIdx], imageIdx );
#if OGRE_PLATFORM == OGRE_PLATFORM_ANDROID
        TrusslineSwappyRecordFrameStart(
            mDevice->mPresentQueue, mSwapchain, imageIdx );
#endif]=])

string(REPLACE "${_acquire_needle}" "${_acquire_replacement}"
       _window_patched "${_window_src}")
if(_window_patched STREQUAL _window_src)
    message(FATAL_ERROR
        "Cannot patch OGRE Vulkan frame pacing: acquire-image anchor missing.")
endif()
set(_window_src "${_window_patched}")

set(_present_needle [=[        VkResult result = vkQueuePresentKHR( mDevice->mPresentQueue, &present );]=])
set(_present_replacement [=[#if OGRE_PLATFORM == OGRE_PLATFORM_ANDROID
        VkResult result = TrusslineSwappyQueuePresent(
            mDevice->mPresentQueue, &present, vkQueuePresentKHR );
#else
        VkResult result = vkQueuePresentKHR( mDevice->mPresentQueue, &present );
#endif]=])

string(REPLACE "${_present_needle}" "${_present_replacement}"
       _window_patched "${_window_src}")
if(_window_patched STREQUAL _window_src)
    message(FATAL_ERROR
        "Cannot patch OGRE Vulkan frame pacing: queue-present anchor missing.")
endif()

file(WRITE "${_device}" "${_device_patched}")
file(WRITE "${_window}" "${_window_patched}")
message(STATUS "OGRE: routed Android Vulkan presentation through Swappy adapter.")
