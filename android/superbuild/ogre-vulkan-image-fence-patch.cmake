# Keep OGRE 14.5.2's per-image fence bookkeeping indexed by the acquired
# swapchain image, not by the independently rotating semaphore slot.
#
# VulkanWindow::acquireNextImage() waits on mImageFences[imageIdx], but the
# pinned source's inline setImageFence() writes mImageFences using
# mCurrentSemaphoreIndex. Vulkan does not require imageIdx to match that slot.
# When they differ, a later acquire can wait on the fence for the frame that was
# just submitted instead of the fence for the acquired image. On the Redmi
# reference device this serialized roughly 16 ms of render-thread work with
# roughly 23.5 ms of GPU work and reduced the Low preset to 24-25 displayed FPS.
#
# Resolve the actual image through VulkanTextureGpuWindow, which already owns
# the authoritative acquired-image index used by _swapBuffers().

if(NOT DEFINED OGRE_SRC)
    message(FATAL_ERROR "OGRE_SRC must point at the pinned OGRE source tree.")
endif()

set(_header "${OGRE_SRC}/RenderSystems/Vulkan/include/OgreVulkanWindow.h")
set(_source "${OGRE_SRC}/RenderSystems/Vulkan/src/OgreVulkanWindow.cpp")

foreach(_file IN ITEMS "${_header}" "${_source}")
    if(NOT EXISTS "${_file}")
        message(FATAL_ERROR
            "Cannot patch Vulkan image-fence bookkeeping: ${_file} does not exist. "
            "Check the OGRE version pin before updating this patch.")
    endif()
endforeach()

file(READ "${_header}" _header_src)
file(READ "${_source}" _source_src)

if(_source_src MATCHES "Trussline: fence the actual acquired swapchain image")
    message(STATUS "OGRE: Vulkan acquired-image fence patch already present.")
    return()
endif()

set(_header_needle [=[        void setImageFence(VkFence fence) { mImageFences[mCurrentSemaphoreIndex] = fence; }]=])
set(_header_replacement [=[        void setImageFence(VkFence fence);]=])

string(FIND "${_header_src}" "${_header_needle}" _header_at)
if(_header_at EQUAL -1)
    message(FATAL_ERROR
        "Cannot patch Vulkan image-fence bookkeeping: setImageFence in ${_header} "
        "does not match OGRE 14.5.2 exactly.")
endif()
string(REPLACE "${_header_needle}" "${_header_replacement}" _header_src "${_header_src}")

set(_source_needle [=[    VkSemaphore VulkanWindow::getRenderFinishedSemaphore() const
    {
        return mRenderFinishedSemaphores[mCurrentSemaphoreIndex];
    }

    //-------------------------------------------------------------------------
    void VulkanWindow::setVSync( bool vSync, uint32 vSyncInterval )]=])
set(_source_replacement [=[    VkSemaphore VulkanWindow::getRenderFinishedSemaphore() const
    {
        return mRenderFinishedSemaphores[mCurrentSemaphoreIndex];
    }

    void VulkanWindow::setImageFence( VkFence fence )
    {
        // Trussline: fence the actual acquired swapchain image. The semaphore
        // slot rotates independently and is not guaranteed to equal imageIdx.
        mImageFences[mTexture->getCurrentImageIdx()] = fence;
    }

    //-------------------------------------------------------------------------
    void VulkanWindow::setVSync( bool vSync, uint32 vSyncInterval )]=])

string(FIND "${_source_src}" "${_source_needle}" _source_at)
if(_source_at EQUAL -1)
    message(FATAL_ERROR
        "Cannot patch Vulkan image-fence bookkeeping: insertion point in ${_source} "
        "does not match OGRE 14.5.2 exactly.")
endif()
string(REPLACE "${_source_needle}" "${_source_replacement}" _source_src "${_source_src}")

file(WRITE "${_header}" "${_header_src}")
file(WRITE "${_source}" "${_source_src}")

message(STATUS "OGRE: Vulkan acquired-image fence patch applied.")
