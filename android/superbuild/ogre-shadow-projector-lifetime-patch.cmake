# Clear every stale texture-projector slot when the shadow cameras are destroyed,
# not just slot 0.
#
# `SceneManager::TextureShadowRenderer::destroyShadowTextures()` destroys all
# `mShadowTextureCameras`, then clears exactly one entry of the
# `AutoParamDataSource::mCurrentTextureProjector[OGRE_MAX_SIMULTANEOUS_LIGHTS]`
# array. Every other slot keeps pointing at a destroyed `Ogre::Camera`.
#
# With a single shadow texture nothing reads the stale slots, which is why this
# has survived upstream. PSSM reads them by construction: the receiver resolves
# `ACT_TEXTURE_WORLDVIEWPROJ_MATRIX_ARRAY` sized to the cascade count, and
# `GpuProgramParameters::_updateAutoParams` loops `getTextureWorldViewProjMatrix(l)`
# for l = 0..cascades-1. The null guard in `getTextureViewProjMatrix` passes
# because the pointer is dangling, not null, and the dereference lands in freed
# memory - observed on device as both SIGSEGV and SIGBUS from
# `Frustum::isFrustumOutOfDate()` / `Frustum::updateFrustum()` under
# `SceneManager::updateGpuProgramParameters` (V-140).
#
# Shadow textures are destroyed and recreated on every reconfiguration, which
# includes every terrain load and every runtime shadow-settings change.

if(NOT DEFINED OGRE_SRC)
    message(FATAL_ERROR "OGRE_SRC must point at the pinned OGRE source tree.")
endif()

set(_source "${OGRE_SRC}/OgreMain/src/OgreTextureShadowRenderer.cpp")
set(_scenemgr "${OGRE_SRC}/OgreMain/src/OgreSceneManager.cpp")

foreach(_file IN ITEMS "${_source}" "${_scenemgr}")
    if(NOT EXISTS "${_file}")
        message(FATAL_ERROR
            "Cannot patch OGRE shadow projector lifetime: ${_file} does not exist. "
            "Check the OGRE version pin before updating this patch.")
    endif()
endforeach()

# --- 2. The choke point: any camera destruction, by any route ----------------
# `destroyShadowTextures` is not the only way a projector's camera dies -
# `destroyAllCameras`, `clearScene` and terrain teardown all route through
# `SceneManager::destroyCamera(const String&)`. Clearing the array there closes
# the hole for every path at once. It is safe because `_setPass` repopulates the
# slots for every pass that actually samples a shadow map, before the auto-param
# update that reads them.
file(READ "${_scenemgr}" _sm_src)

if(_sm_src MATCHES "Trussline: the auto-param data source keeps raw Frustum pointers")
    message(STATUS "OGRE: destroyCamera projector clear already present.")
else()
    set(_sm_needle [=[        // Notify render system
        if(mDestRenderSystem)
            mDestRenderSystem->_notifyCameraRemoved(i->second);
        OGRE_DELETE i->second;]=])

    set(_sm_replacement [=[        // Trussline: the auto-param data source keeps raw Frustum pointers for
        // projective texturing and PSSM cascades, and nothing clears them when
        // the camera behind them dies. ACT_TEXTURE_WORLDVIEWPROJ_MATRIX_ARRAY
        // reads slots 0..cascades-1 unconditionally, so a stale slot is a
        // use-after-free, not merely a wrong matrix (V-140).
        for (size_t _tl_i = 0; _tl_i < OGRE_MAX_SIMULTANEOUS_LIGHTS; ++_tl_i)
            mAutoParamDataSource->setTextureProjector(NULL, _tl_i);

        // Notify render system
        if(mDestRenderSystem)
            mDestRenderSystem->_notifyCameraRemoved(i->second);
        OGRE_DELETE i->second;]=])

    string(REPLACE "${_sm_needle}" "${_sm_replacement}" _sm_patched "${_sm_src}")
    if(_sm_patched STREQUAL _sm_src)
        message(FATAL_ERROR
            "Cannot patch OGRE shadow projector lifetime: destroyCamera() did not "
            "match OGRE 14.5.2 exactly.")
    endif()
    file(WRITE "${_scenemgr}" "${_sm_patched}")
    message(STATUS "OGRE: destroyCamera now clears stale texture projectors.")
endif()

# --- 3. The clamp that does not clamp ---------------------------------------
# `resolveShadowTexture` computes `mShadowTextureCameras.size() - shadowIndex`
# on size_t and calls it a clamp. When the texture list is longer than the camera
# list - which is what `ensureShadowTexturesCreated` leaves behind if camera
# creation throws part-way - the subtraction wraps to SIZE_MAX, the clamp becomes
# a no-op, and the loop indexes off the end of the vector. Whatever it reads is
# then stored as a texture projector and later dereferenced.
file(READ "${_source}" _clamp_src)

if(_clamp_src MATCHES "Trussline: the original clamp subtracted on size_t")
    message(STATUS "OGRE: shadow camera clamp fix already present.")
else()
    set(_clamp_needle [=[    layers = std::min(layers, mShadowTextureCameras.size() - shadowIndex); // clamp]=])

    set(_clamp_replacement [=[    // Trussline: the original clamp subtracted on size_t and wrapped to SIZE_MAX
    // whenever shadowIndex exceeded the camera count, turning the clamp into a
    // no-op and the loop below into an out-of-bounds read (V-140).
    const size_t _tl_available = shadowIndex < mShadowTextureCameras.size()
                               ? mShadowTextureCameras.size() - shadowIndex : size_t(0);
    // shadowIndex == size() is ordinary: it is the no-shadow fallback unit, and
    // the original subtraction yields 0 there too. Only shadowIndex > size() is
    // the wrap, and only that case changes behaviour.
    if (shadowIndex > mShadowTextureCameras.size())
    {
        static bool _tl_warned = false;
        if (!_tl_warned)
        {
            _tl_warned = true;
            LogManager::getSingleton().logError(StringUtil::format(
                "shadow texture index %zu exceeds the %zu shadow cameras (%zu textures) - "
                "clamped; upstream would have read past the camera list",
                shadowIndex, mShadowTextureCameras.size(), mShadowTextures.size()));
        }
    }
    layers = std::min(layers, _tl_available);]=])

    string(REPLACE "${_clamp_needle}" "${_clamp_replacement}" _clamp_patched "${_clamp_src}")
    if(_clamp_patched STREQUAL _clamp_src)
        message(FATAL_ERROR
            "Cannot patch OGRE shadow projector lifetime: the resolveShadowTexture "
            "clamp did not match OGRE 14.5.2 exactly.")
    endif()
    file(WRITE "${_source}" "${_clamp_patched}")
    message(STATUS "OGRE: shadow camera clamp no longer underflows.")
endif()

# --- 1. The originally observed site ----------------------------------------
file(READ "${_source}" _source_src)

if(_source_src MATCHES "Trussline: every shadow camera above has just been destroyed")
    message(STATUS "OGRE: shadow projector lifetime patch already present.")
    return()
endif()

set(_needle [=[    // set by render*TextureShadowedQueueGroupObjects
    mSceneManager->mAutoParamDataSource->setTextureProjector(NULL, 0);]=])

set(_replacement [=[    // set by render*TextureShadowedQueueGroupObjects
    // Trussline: every shadow camera above has just been destroyed, so every
    // projector slot that referenced one now dangles - not only slot 0. PSSM
    // reads slots 0..cascades-1 through ACT_TEXTURE_WORLDVIEWPROJ_MATRIX_ARRAY,
    // and the null guard in getTextureViewProjMatrix does not catch a dangling
    // pointer.
    for (size_t _tl_i = 0; _tl_i < OGRE_MAX_SIMULTANEOUS_LIGHTS; ++_tl_i)
        mSceneManager->mAutoParamDataSource->setTextureProjector(NULL, _tl_i);]=])

string(REPLACE "${_needle}" "${_replacement}" _source_patched "${_source_src}")
if(_source_patched STREQUAL _source_src)
    message(FATAL_ERROR
        "Cannot patch OGRE shadow projector lifetime: the single-slot clear in "
        "destroyShadowTextures() did not match OGRE 14.5.2 exactly.")
endif()

file(WRITE "${_source}" "${_source_patched}")
message(STATUS "OGRE: shadow texture projectors are now fully cleared on destroy.")
