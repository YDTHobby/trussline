# Make the solids render-queue organisation mode settable at runtime.
#
# ROADMAP 6.1 asks for a front-to-back overdraw pass, and V-129 correctly refused
# to switch blind: solids render with `OM_PASS_GROUP` (state-grouped, good for
# batching) and moving to `OM_SORT_ASCENDING` (front-to-back, good for overdraw)
# is a genuine trade, not a free win. AGENTS.md forbids unmeasured optimisation.
#
# Measuring it needs the mode to be switchable *within one build*, otherwise the
# A/B compares two binaries and confounds the result. `SceneManager` hardcodes
# `OM_PASS_GROUP` at the render call, so this exposes it as a member with a
# setter and leaves the default exactly as upstream. With the CVar off, the
# generated code is identical in behaviour to stock OGRE.

if(NOT DEFINED OGRE_SRC)
    message(FATAL_ERROR "OGRE_SRC must point at the pinned OGRE source tree.")
endif()

set(_header "${OGRE_SRC}/OgreMain/include/OgreSceneManager.h")
set(_source "${OGRE_SRC}/OgreMain/src/OgreSceneManager.cpp")

foreach(_file IN ITEMS "${_header}" "${_source}")
    if(NOT EXISTS "${_file}")
        message(FATAL_ERROR
            "Cannot patch OGRE solids organisation: ${_file} does not exist. "
            "Check the OGRE version pin before updating this patch.")
    endif()
endforeach()

file(READ "${_header}" _header_src)
file(READ "${_source}" _source_src)

if(_source_src MATCHES "Trussline: solids organisation mode is settable")
    message(STATUS "OGRE: solids organisation patch already present.")
    return()
endif()

# --- header: member + setter ------------------------------------------------
set(_header_needle [=[        void _renderQueueGroupObjects(RenderQueueGroup* group,]=])

set(_header_replacement [=[// Trussline: this patch is Android-only (the desktop build takes OGRE from
// conan, unpatched), so callers must guard on this macro or they break desktop.
#define OGRE_HAS_TRUSSLINE_SOLIDS_ORGANISATION 1

        /** Trussline: choose how opaque geometry is organised for rendering.

            Defaults to `OM_PASS_GROUP`, which is stock OGRE behaviour - group by
            pass, minimising state changes. `OM_SORT_ASCENDING` renders
            front-to-back instead, trading batching for early-Z rejection. Which
            wins is scene- and GPU-dependent, so this exists to be measured
            rather than assumed (ROADMAP 6.1).
        */
        void setSolidsOrganisationMode(QueuedRenderableCollection::OrganisationMode mode)
        {
            mSolidsOrganisationMode = mode;
        }
        QueuedRenderableCollection::OrganisationMode getSolidsOrganisationMode() const
        {
            return mSolidsOrganisationMode;
        }
        QueuedRenderableCollection::OrganisationMode mSolidsOrganisationMode =
            QueuedRenderableCollection::OM_PASS_GROUP;

        void _renderQueueGroupObjects(RenderQueueGroup* group,]=])

string(REPLACE "${_header_needle}" "${_header_replacement}" _header_patched "${_header_src}")
if(_header_patched STREQUAL _header_src)
    message(FATAL_ERROR
        "Cannot patch OGRE solids organisation: the _renderQueueGroupObjects "
        "declaration did not match OGRE 14.5.2 exactly.")
endif()

# --- source: use the member at the render call ------------------------------
set(_source_needle [=[            _renderQueueGroupObjects(pGroup, QueuedRenderableCollection::OM_PASS_GROUP);]=])

set(_source_replacement [=[            // Trussline: solids organisation mode is settable so the ROADMAP 6.1
            // front-to-back trade can be A/B'd inside one build. Default is
            // OM_PASS_GROUP, i.e. unchanged from upstream.
            _renderQueueGroupObjects(pGroup, mSolidsOrganisationMode);]=])

string(REPLACE "${_source_needle}" "${_source_replacement}" _source_patched "${_source_src}")
if(_source_patched STREQUAL _source_src)
    message(FATAL_ERROR
        "Cannot patch OGRE solids organisation: the OM_PASS_GROUP render call "
        "did not match OGRE 14.5.2 exactly.")
endif()

file(WRITE "${_header}" "${_header_patched}")
file(WRITE "${_source}" "${_source_patched}")
message(STATUS "OGRE: solids render-queue organisation is now settable at runtime.")
