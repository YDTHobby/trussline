# Implement the Android surface lifecycle callbacks that OGRE 14.5.2 declares
# but leaves empty. GameActivity owns the ANativeWindow and may destroy it while
# the process and all game state remain alive; retaining a VkSurfaceKHR created
# from that dead window makes the first resumed frame invalid.

if(NOT DEFINED OGRE_SRC)
    message(FATAL_ERROR "OGRE_SRC must point at the pinned OGRE source tree.")
endif()

set(_header
    "${OGRE_SRC}/RenderSystems/Vulkan/include/OgreVulkanWindow.h")
set(_source
    "${OGRE_SRC}/RenderSystems/Vulkan/src/OgreVulkanWindow.cpp")

foreach(_file IN ITEMS "${_header}" "${_source}")
    if(NOT EXISTS "${_file}")
        message(FATAL_ERROR
            "Cannot patch OGRE Vulkan lifecycle: ${_file} does not exist. "
            "Check the OGRE version pin before updating this patch.")
    endif()
endforeach()

file(READ "${_header}" _header_src)
file(READ "${_source}" _source_src)

if(_header_src MATCHES "Trussline: GameActivity owns the ANativeWindow lifecycle")
    message(STATUS "OGRE: Vulkan Android lifecycle patch already present.")
    return()
endif()

set(_header_needle [=[#if OGRE_PLATFORM == OGRE_PLATFORM_ANDROID
        void _notifySurfaceDestroyed() override {}
        void _notifySurfaceCreated(void* window, void* config) override {}
#endif]=])

set(_header_replacement [=[#if OGRE_PLATFORM == OGRE_PLATFORM_ANDROID
        // Trussline: GameActivity owns the ANativeWindow lifecycle. Keep this
        // RenderWindow (and its viewports/listeners) while replacing only the
        // Vulkan surface and swapchain when Android replaces the native window.
        void _notifySurfaceDestroyed() override;
        void _notifySurfaceCreated(void* window, void* config) override;
#endif]=])

string(REPLACE "${_header_needle}" "${_header_replacement}"
       _header_patched "${_header_src}")
if(_header_patched STREQUAL _header_src)
    message(FATAL_ERROR
        "Cannot patch OGRE Vulkan lifecycle: the empty callback declarations "
        "did not match OGRE 14.5.2 exactly.")
endif()

# destroy() can run after APP_CMD_TERM_WINDOW, when the callback has already
# released the swapchain. OGRE's original function assumes it always owns one.
set(_destroy_needle [=[    void VulkanWindow::destroySwapchain( void )
    {
        for(auto imf : mImageFences)]=])

set(_destroy_replacement [=[    void VulkanWindow::destroySwapchain( void )
    {
        if( !mSwapchain )
            return;

        for(auto imf : mImageFences)]=])

string(REPLACE "${_destroy_needle}" "${_destroy_replacement}"
       _source_patched "${_source_src}")
if(_source_patched STREQUAL _source_src)
    message(FATAL_ERROR
        "Cannot patch OGRE Vulkan lifecycle: destroySwapchain() did not match "
        "OGRE 14.5.2 exactly.")
endif()
set(_source_src "${_source_patched}")

set(_namespace_end [=[}  // namespace Ogre]=])
set(_callbacks [=[#if OGRE_PLATFORM == OGRE_PLATFORM_ANDROID
    void VulkanWindow::_notifySurfaceDestroyed()
    {
        if( !mSurfaceKHR )
            return;

        LogManager::getSingleton().logMessage(
            "[VulkanWindow] Android surface destroyed; releasing swapchain");

        // No Vulkan work may retain the swapchain or its ANativeWindow after
        // APP_CMD_TERM_WINDOW returns. This also clears delayed API handles.
        mDevice->stall();
        destroySwapchain();
        vkDestroySurfaceKHR( mDevice->mInstance, mSurfaceKHR, 0 );
        mSurfaceKHR = 0;
        mWindowHandle = 0;
        mActive = false;
    }

    void VulkanWindow::_notifySurfaceCreated(void* window, void* config)
    {
        (void)config;
        OgreAssert( window, "Android surface creation requires an ANativeWindow" );

        // A duplicate INIT_WINDOW is not expected, but replacing an existing
        // surface is safer than leaking it or keeping two windows alive.
        if( mSurfaceKHR )
            _notifySurfaceDestroyed();

        mWindowHandle = reinterpret_cast<size_t>( window );
        mWidth = static_cast<uint32>( ANativeWindow_getWidth(
            static_cast<ANativeWindow*>( window ) ) );
        mHeight = static_cast<uint32>( ANativeWindow_getHeight(
            static_cast<ANativeWindow*>( window ) ) );
        OgreAssert( mWidth > 0u && mHeight > 0u,
                    "Android surface has an invalid extent" );

        createSurface( mWindowHandle );
        createSwapchain();
        mActive = true;
        mVisible = true;

        LogManager::getSingleton().stream()
            << "[VulkanWindow] Android surface recreated at logical extent "
            << mWidth << "x" << mHeight;
    }
#endif

}  // namespace Ogre]=])

string(REPLACE "${_namespace_end}" "${_callbacks}"
       _source_patched "${_source_src}")
if(_source_patched STREQUAL _source_src)
    message(FATAL_ERROR
        "Cannot patch OGRE Vulkan lifecycle: namespace insertion point missing.")
endif()

file(WRITE "${_header}" "${_header_patched}")
file(WRITE "${_source}" "${_source_patched}")
message(STATUS "OGRE: implemented Vulkan Android surface release/recreation.")
