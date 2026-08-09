# Enable OGRE's dormant Vulkan pre-rotation path without confusing the
# application's logical window size with the swapchain's physical extent.
#
# WHY THIS EXISTS
#
# OGRE 14.5.2 already contains both pieces needed after swapchain creation:
# VulkanRenderSystem::_convertProjectionMatrix() rotates clip space according
# to VulkanWindow::getSurfaceTransform(), and _setViewport() swaps viewport
# dimensions for 90/270 degree transforms. But VulkanWindow::createSwapchain()
# never activates them: the block which copies surfaceCaps.currentTransform to
# mSurfaceTransform is #if 0'd out.
#
# On a portrait-native phone running Trussline's sensorLandscape activity that
# leaves preTransform=IDENTITY while Android reports ROTATE_90 or ROTATE_270.
# Presentation succeeds, but every frame is VK_SUBOPTIMAL_KHR and SurfaceFlinger
# must rotate the full framebuffer.
#
# Simply deleting the #if 0 is not safe. The dormant code swaps mWidth/mHeight
# *after* allocating the window texture and depth texture, which would leave
# those attachments at the opposite extent from the swapchain. It also turns
# RenderWindow's public dimensions into the portrait/native extent, giving
# auto-aspect cameras and UI a portrait aspect ratio even though the activity
# is logically landscape. Recreating the swapchain a second time can swap the
# already-swapped values again.
#
# This patch keeps two coordinate spaces explicit:
#
#   mWidth/mHeight                 logical Android surface (landscape)
#   swapchainWidth/swapchainHeight physical pre-rotated buffers (portrait)
#
# OGRE's projection and viewport conversion then maps the former into the
# latter. OGRE 14.5.2's dormant projection path uses a positive clip-space
# rotation, which visual verification shows is backwards after Vulkan's Y-axis
# conversion: ROTATE_90 displays the game layer upside-down relative to
# Android's system UI. This patch makes that mapping explicit and negative.
# The texture, depth texture and VkSwapchain all use the physical extent, while
# cameras, viewports and the app's resize polling retain the logical extent.
#
# Invoked as: cmake -DOGRE_SRC=<dir> -P ogre-vulkan-prerotation-patch.cmake

if(NOT DEFINED OGRE_SRC)
    message(FATAL_ERROR "OGRE_SRC must be set.")
endif()

set(_window_file
    "${OGRE_SRC}/RenderSystems/Vulkan/src/OgreVulkanWindow.cpp")
set(_render_system_file
    "${OGRE_SRC}/RenderSystems/Vulkan/src/OgreVulkanRenderSystem.cpp")

foreach(_file IN ITEMS "${_window_file}" "${_render_system_file}")
    if(NOT EXISTS "${_file}")
        message(FATAL_ERROR
            "Cannot patch OGRE Vulkan pre-rotation: ${_file} does not exist. "
            "The upstream layout has probably changed; check the pinned tag in "
            "android/superbuild/CMakeLists.txt.")
    endif()
endforeach()

# The application-side half is already present in OGRE 14.5.2. Treat its
# disappearance as an upstream contract change instead of silently enabling a
# preTransform that would display unrotated content.
file(READ "${_render_system_file}" _render_system_src)
if(NOT _render_system_src MATCHES "Trussline: map VkSurfaceTransform" AND
   NOT _render_system_src MATCHES
       "win->getSurfaceTransform\\(\\).*VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR")
    message(FATAL_ERROR
        "Cannot enable OGRE Vulkan pre-rotation: the projection-matrix transform "
        "path was not found in OgreVulkanRenderSystem.cpp. Re-read the pinned "
        "source before changing this patch.")
endif()
if(NOT _render_system_src MATCHES
   "VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR.*VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR")
    message(FATAL_ERROR
        "Cannot enable OGRE Vulkan pre-rotation: the rotated viewport path was "
        "not found in OgreVulkanRenderSystem.cpp.")
endif()

# The positive rotation in OGRE 14.5.2 is the opposite of what its Vulkan
# clip-space convention requires. This was not observable while
# mSurfaceTransform was permanently IDENTITY; enabling the window half exposes
# it as a 180-degree visual error (wrong +90 versus required -90).
if(NOT _render_system_src MATCHES "Trussline: map VkSurfaceTransform")
    set(_rotation_needle [=[            int transform = win->getSurfaceTransform();
            if (transform != VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR)
            {
                auto angle = Degree(90) * (transform - 1);
                dest = Matrix4(Quaternion(angle, Vector3::UNIT_Z)) * dest;
            }]=])

    set(_rotation_replacement [=[            // Trussline: map VkSurfaceTransform explicitly. The numeric enum
            // values are bit flags, not quarter-turn indices, and Vulkan's
            // inverted clip-space Y makes the required rotation negative.
            Real angle = 0;
            switch (win->getSurfaceTransform())
            {
            case VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR:
                angle = -90;
                break;
            case VK_SURFACE_TRANSFORM_ROTATE_180_BIT_KHR:
                angle = -180;
                break;
            case VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR:
                angle = -270;
                break;
            default:
                break;
            }
            if (angle != 0)
                dest = Matrix4(Quaternion(Degree(angle), Vector3::UNIT_Z)) * dest;]=])

    string(REPLACE "${_rotation_needle}" "${_rotation_replacement}"
           _render_system_patched "${_render_system_src}")
    if(_render_system_patched STREQUAL _render_system_src)
        message(FATAL_ERROR
            "Cannot patch OGRE Vulkan pre-rotation: the projection rotation "
            "block did not match v14.5.2 exactly.")
    endif()
    file(WRITE "${_render_system_file}" "${_render_system_patched}")
    set(_render_system_src "${_render_system_patched}")
endif()

# Screen-space systems (MyGUI and ImGui) use tight scissor rectangles. Rotating
# their projection without rotating the scissor clips every widget away. Apply
# the same logical-to-physical mapping Android documents for pre-rotation.
if(NOT _render_system_src MATCHES "Trussline: rotate logical scissor rectangles")
    set(_scissor_needle [=[        else
        {
            mScissorRect = {{int32(rect.left), int32(rect.top)}, {uint32(rect.width()), uint32(rect.height())}};
        }]=])

    set(_scissor_replacement [=[        else
        {
            // Trussline: rotate logical scissor rectangles into the physical
            // pre-rotated swapchain. MyGUI and ImGui both depend on this.
            Rect rotatedRect = rect;
            if (auto win = dynamic_cast<VulkanWindow*>(mActiveRenderTarget))
            {
                const int32 bufferWidth = static_cast<int32>(win->getTexture()->getWidth());
                const int32 bufferHeight = static_cast<int32>(win->getTexture()->getHeight());
                switch (win->getSurfaceTransform())
                {
                case VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR:
                    rotatedRect = Rect(bufferWidth - rect.bottom, rect.left,
                                       bufferWidth - rect.top, rect.right);
                    break;
                case VK_SURFACE_TRANSFORM_ROTATE_180_BIT_KHR:
                    rotatedRect = Rect(bufferWidth - rect.right, bufferHeight - rect.bottom,
                                       bufferWidth - rect.left, bufferHeight - rect.top);
                    break;
                case VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR:
                    rotatedRect = Rect(rect.top, bufferHeight - rect.right,
                                       rect.bottom, bufferHeight - rect.left);
                    break;
                default:
                    break;
                }
            }
            mScissorRect = {{int32(rotatedRect.left), int32(rotatedRect.top)},
                            {uint32(rotatedRect.width()), uint32(rotatedRect.height())}};
        }]=])

    string(REPLACE "${_scissor_needle}" "${_scissor_replacement}"
           _render_system_patched "${_render_system_src}")
    if(_render_system_patched STREQUAL _render_system_src)
        message(FATAL_ERROR
            "Cannot patch OGRE Vulkan pre-rotation: the scissor block did not "
            "match v14.5.2 exactly.")
    endif()
    file(WRITE "${_render_system_file}" "${_render_system_patched}")
    set(_render_system_src "${_render_system_patched}")
endif()

# OGRE's dormant viewport code only swapped width/height. That is sufficient
# for a full-screen viewport at (0,0), but wrong for every sub-viewport because
# the origin must rotate as well.
if(NOT _render_system_src MATCHES "Trussline: rotate logical viewport rectangles")
    set(_viewport_needle [=[            if (auto win = dynamic_cast<VulkanWindow*>(mActiveRenderTarget))
            {
                if (win->getSurfaceTransform() &
                    (VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR | VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR))
                {
                    std::swap(vpRect.bottom, vpRect.right);
                    std::swap(vpRect.top, vpRect.left);
                }
            }]=])

    set(_viewport_replacement [=[            if (auto win = dynamic_cast<VulkanWindow*>(mActiveRenderTarget))
            {
                // Trussline: rotate logical viewport rectangles into the
                // physical pre-rotated swapchain, including their origin.
                const Rect logicalRect = vpRect;
                const int32 bufferWidth = static_cast<int32>(win->getTexture()->getWidth());
                const int32 bufferHeight = static_cast<int32>(win->getTexture()->getHeight());
                switch (win->getSurfaceTransform())
                {
                case VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR:
                    vpRect = Rect(bufferWidth - logicalRect.bottom, logicalRect.left,
                                  bufferWidth - logicalRect.top, logicalRect.right);
                    break;
                case VK_SURFACE_TRANSFORM_ROTATE_180_BIT_KHR:
                    vpRect = Rect(bufferWidth - logicalRect.right, bufferHeight - logicalRect.bottom,
                                  bufferWidth - logicalRect.left, bufferHeight - logicalRect.top);
                    break;
                case VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR:
                    vpRect = Rect(logicalRect.top, bufferHeight - logicalRect.right,
                                  logicalRect.bottom, bufferHeight - logicalRect.left);
                    break;
                default:
                    break;
                }
            }]=])

    string(REPLACE "${_viewport_needle}" "${_viewport_replacement}"
           _render_system_patched "${_render_system_src}")
    if(_render_system_patched STREQUAL _render_system_src)
        message(FATAL_ERROR
            "Cannot patch OGRE Vulkan pre-rotation: the viewport block did not "
            "match v14.5.2 exactly.")
    endif()
    file(WRITE "${_render_system_file}" "${_render_system_patched}")
    set(_render_system_src "${_render_system_patched}")
endif()

# Frustum caches the render-system projection matrix, but Vulkan pre-rotation
# depends on the active render target. Shadow and survey-map RTTs can rebuild a
# camera's cache while an unrotated texture target is active; the main window
# would then reuse that matrix and present the 3D scene 90 degrees sideways.
# Invalidate the viewport camera after _setRenderTarget() selects its target so
# its API-specific projection is rebuilt in the matching transform context.
if(NOT _render_system_src MATCHES "Trussline: projection conversion is render-target-specific")
    set(_camera_include_needle [=[#include "OgreGpuProgramManager.h"
#include "OgreViewport.h"]=])
    set(_camera_include_replacement [=[#include "OgreCamera.h"
#include "OgreGpuProgramManager.h"
#include "OgreViewport.h"]=])

    string(REPLACE "${_camera_include_needle}" "${_camera_include_replacement}"
           _render_system_patched "${_render_system_src}")
    if(_render_system_patched STREQUAL _render_system_src)
        message(FATAL_ERROR
            "Cannot patch OGRE Vulkan pre-rotation: the camera include insertion "
            "point did not match v14.5.2 exactly.")
    endif()
    set(_render_system_src "${_render_system_patched}")

    set(_target_projection_needle [=[            auto target = vp->getTarget();
            _setRenderTarget(target);
            mActiveViewport = vp;]=])
    set(_target_projection_replacement [=[            auto target = vp->getTarget();
            _setRenderTarget(target);

            // Trussline: projection conversion is render-target-specific when
            // the Android window is pre-rotated. Frustum caches the converted
            // matrix, so discard a value that an RTT may have produced before
            // this viewport became active.
            if (auto camera = vp->getCamera())
                camera->setAspectRatio(camera->getAspectRatio());

            mActiveViewport = vp;]=])

    string(REPLACE "${_target_projection_needle}" "${_target_projection_replacement}"
           _render_system_patched "${_render_system_src}")
    if(_render_system_patched STREQUAL _render_system_src)
        message(FATAL_ERROR
            "Cannot patch OGRE Vulkan pre-rotation: the viewport target switch "
            "did not match v14.5.2 exactly.")
    endif()
    file(WRITE "${_render_system_file}" "${_render_system_patched}")
    set(_render_system_src "${_render_system_patched}")
endif()

file(READ "${_window_file}" _src)

# Idempotent because ExternalProject may re-run its patch step after a stamp is
# invalidated.
if(_src MATCHES "Trussline: keep the logical surface extent")
    message(STATUS "OGRE: Vulkan pre-rotation patch already present.")
    return()
endif()

set(_size_needle
"        // Swapchain may be smaller/bigger than requested
        mWidth = Math::Clamp(mWidth, surfaceCaps.minImageExtent.width, surfaceCaps.maxImageExtent.width);
        mHeight =
            Math::Clamp(mHeight, surfaceCaps.minImageExtent.height, surfaceCaps.maxImageExtent.height);

        mTexture->setWidth(mWidth);
        mTexture->setHeight(mHeight);
        mTexture->createInternalResources();

        mDepthTexture->setWidth(mWidth);
        mDepthTexture->setHeight(mHeight);
        mDepthTexture->setNumMipmaps(0);
        mDepthTexture->createInternalResources();")

set(_size_replacement
"        // Trussline: keep the logical surface extent (the activity's landscape
        // coordinate space) separate from the physical, pre-rotated swapchain
        // extent (the portrait-native display buffer on the reference phone).
        // Cameras, UI and RenderWindow report the former; Vulkan attachments
        // use the latter.
#if OGRE_PLATFORM == OGRE_PLATFORM_ANDROID
        if (surfaceCaps.currentExtent.width != 0xFFFFFFFFu)
        {
            mWidth = surfaceCaps.currentExtent.width;
            mHeight = surfaceCaps.currentExtent.height;
        }
        else
        {
            mWidth = Math::Clamp(mWidth, surfaceCaps.minImageExtent.width, surfaceCaps.maxImageExtent.width);
            mHeight = Math::Clamp(mHeight, surfaceCaps.minImageExtent.height, surfaceCaps.maxImageExtent.height);
        }
        mSurfaceTransform = surfaceCaps.currentTransform;
#else
        // Swapchain may be smaller/bigger than requested
        mWidth = Math::Clamp(mWidth, surfaceCaps.minImageExtent.width, surfaceCaps.maxImageExtent.width);
        mHeight = Math::Clamp(mHeight, surfaceCaps.minImageExtent.height, surfaceCaps.maxImageExtent.height);
#endif

        uint32 swapchainWidth = mWidth;
        uint32 swapchainHeight = mHeight;
        if (mSurfaceTransform &
            (VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR | VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR))
        {
            std::swap(swapchainWidth, swapchainHeight);
        }

        mTexture->setWidth(swapchainWidth);
        mTexture->setHeight(swapchainHeight);
        mTexture->createInternalResources();

        mDepthTexture->setWidth(swapchainWidth);
        mDepthTexture->setHeight(swapchainHeight);
        mDepthTexture->setNumMipmaps(0);
        mDepthTexture->createInternalResources();")

string(REPLACE "${_size_needle}" "${_size_replacement}" _patched "${_src}")
if(_patched STREQUAL _src)
    message(FATAL_ERROR
        "Cannot patch OGRE Vulkan pre-rotation: the attachment-sizing block did "
        "not match v14.5.2 exactly. Re-read OgreVulkanWindow.cpp before changing "
        "the version pin or this patch.")
endif()
set(_src "${_patched}")

set(_extent_needle
"        swapchainCreateInfo.imageExtent.width = getWidth();
        swapchainCreateInfo.imageExtent.height = getHeight();")
set(_extent_replacement
"        swapchainCreateInfo.imageExtent.width = swapchainWidth;
        swapchainCreateInfo.imageExtent.height = swapchainHeight;")

string(REPLACE "${_extent_needle}" "${_extent_replacement}" _patched "${_src}")
if(_patched STREQUAL _src)
    message(FATAL_ERROR
        "Cannot patch OGRE Vulkan pre-rotation: the swapchain imageExtent block "
        "did not match v14.5.2 exactly.")
endif()
set(_src "${_patched}")

set(_disabled_needle [=[#if 0
        // https://developer.android.com/games/optimize/vulkan-prerotation
        mSurfaceTransform = surfaceCaps.currentTransform;
        if (mSurfaceTransform & (VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR | VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR))
        {
            std::swap(swapchainCreateInfo.imageExtent.width, swapchainCreateInfo.imageExtent.height);
            std::swap(mWidth, mHeight);
        }
        swapchainCreateInfo.preTransform = mSurfaceTransform;
        LogManager::getSingleton().stream() << "[VulkanWindow] SurfaceTransform = " << mSurfaceTransform;
#endif
        swapchainCreateInfo.preTransform = mSurfaceTransform;]=])

set(_enabled_replacement [=[        // Matching currentTransform tells Android the application has already
        // rotated its output and avoids a SurfaceFlinger composition pass.
        // VulkanRenderSystem applies the matching clip-space and viewport
        // transforms when mSurfaceTransform is non-identity.
        swapchainCreateInfo.preTransform = mSurfaceTransform;
        LogManager::getSingleton().stream()
            << "[VulkanWindow] SurfaceTransform = " << mSurfaceTransform
            << ", logical extent = " << mWidth << "x" << mHeight
            << ", swapchain extent = " << swapchainWidth << "x" << swapchainHeight;]=])

string(REPLACE "${_disabled_needle}" "${_enabled_replacement}" _patched "${_src}")
if(_patched STREQUAL _src)
    message(FATAL_ERROR
        "Cannot patch OGRE Vulkan pre-rotation: the disabled upstream block did "
        "not match v14.5.2 exactly.")
endif()

file(WRITE "${_window_file}" "${_patched}")
message(STATUS
    "OGRE: enabled Vulkan pre-rotation with separate logical and swapchain extents.")
