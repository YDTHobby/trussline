# Bound the Vulkan staging copy during texture upload.
#
# `VulkanHardwarePixelBuffer::lockImpl` sizes the staging allocation from the
# *destination* box and the parent texture's format. `PixelUtil::bulkPixelConversion`
# derives the length it writes from the *source*. Nothing reconciles the two.
#
# The guard that would have caught a disagreement - an `OgreAssert` on matching
# formats inside the compressed fast path - expands to a plain `assert()` when
# `OGRE_ASSERT_MODE == 1` and `OGRE_DEBUG_MODE` is set, so it vanishes wherever
# NDEBUG is defined. What remains is a `memcpy` that can run off the end of the
# mapped VMA block: an out-of-bounds *write* during texture upload.
#
# Two reasons this is worth a patch rather than a note:
#
#   1. It is reachable from downloaded mod content. A mod supplies arbitrary
#      DDS/KTX bytes and they funnel through here; refusing a malformed upload is
#      strictly better than trusting it, and Phase 8 makes that traffic routine.
#   2. It is live today on any device that keeps block-compressed data
#      compressed all the way to the upload. Found on the x86_64 emulator's
#      SwiftShader stack (V-152), which advertises `textureCompressionBC` and so
#      uploads the inherited dashboard DDS files as DXT. The Mali reference
#      device never reaches this path at all: it lacks BC, so OGRE decodes DXT to
#      RGBA on load and uploads uncompressed.
#
# The refusal leaves the surface undefined rather than aborting - a wrong-looking
# texture is a better failure than a corrupted heap - and logs enough to identify
# the offending file without a debugger.

if(NOT DEFINED OGRE_SRC)
    message(FATAL_ERROR "OGRE_SRC must point at the pinned OGRE source tree.")
endif()

set(_source "${OGRE_SRC}/RenderSystems/Vulkan/src/OgreVulkanTextureGpu.cpp")

if(NOT EXISTS "${_source}")
    message(FATAL_ERROR
        "Cannot patch the Vulkan blit bounds: ${_source} does not exist. "
        "Check the OGRE version pin before updating this patch.")
endif()

file(READ "${_source}" _source_src)

if(_source_src MATCHES "Trussline: bound the staging copy")
    message(STATUS "OGRE: Vulkan blit-bounds patch already present.")
    return()
endif()

# --- 1/2: the log manager is not otherwise reachable from this translation unit.

set(_inc_needle [=[#include "OgreVulkanTextureGpuWindow.h"]=])

set(_inc_replacement [=[#include "OgreVulkanTextureGpuWindow.h"
#include "OgreLogManager.h"]=])

string(FIND "${_source_src}" "${_inc_needle}" _inc_at)
if(_inc_at EQUAL -1)
    message(FATAL_ERROR
        "Cannot patch the Vulkan blit bounds: the include block in ${_source} "
        "does not match the pinned OGRE version.")
endif()

string(REPLACE "${_inc_needle}" "${_inc_replacement}" _source_src "${_source_src}")

# --- 2/2: the bounded copy itself.

set(_blit_needle [=[    void VulkanHardwarePixelBuffer::blitFromMemory(const PixelBox& src, const Box& dstBox)
    {
        OgreAssert(src.getSize() == dstBox.getSize(), "scaling currently not supported");
        lock(dstBox, HBL_WRITE_ONLY);
        PixelUtil::bulkPixelConversion(src, mCurrentLock);
        unlock();
    }]=])

set(_blit_replacement [=[    void VulkanHardwarePixelBuffer::blitFromMemory(const PixelBox& src, const Box& dstBox)
    {
        OgreAssert(src.getSize() == dstBox.getSize(), "scaling currently not supported");
        const PixelBox& dst = lock(dstBox, HBL_WRITE_ONLY);

        // Trussline: bound the staging copy. `lockImpl` allocated from `dst`;
        // `bulkPixelConversion` writes a length derived from `src`, and the
        // assert that should reconcile them is compiled out in release builds.
        // An overrun here is an out-of-bounds write into a mapped VMA block.
        const bool tl_compressed =
            PixelUtil::isCompressed(src.format) || PixelUtil::isCompressed(dst.format);

        size_t tl_writes = 0;
        if (tl_compressed)
        {
            // The compressed fast path copies whole slices sized from `src`.
            tl_writes = PixelUtil::getMemorySize(src.getWidth(), src.getHeight(), 1, src.format) *
                        src.getDepth();
        }
        else if (src.format == dst.format)
        {
            tl_writes = src.getConsecutiveSize();
        }
        // Otherwise it converts pixel by pixel, bounded by `dst`, and is safe.

        const size_t tl_capacity = dst.getConsecutiveSize();
        const bool tl_recode = tl_compressed && src.format != dst.format;

        if (tl_writes > tl_capacity || tl_recode)
        {
            LogManager::getSingleton().stream(LML_CRITICAL)
                << "Trussline: refusing an out-of-bounds texture upload for '"
                << mParent->getName() << "' face " << int(mFace) << " mip " << mLevel << " - source "
                << PixelUtil::getFormatName(src.format) << " " << src.getWidth() << "x"
                << src.getHeight() << "x" << src.getDepth() << " would write " << tl_writes
                << " byte(s) into a " << PixelUtil::getFormatName(dst.format) << " "
                << dst.getWidth() << "x" << dst.getHeight() << "x" << dst.getDepth()
                << " staging buffer of " << tl_capacity << " byte(s)"
                << (tl_recode ? " (and cannot transcode between block formats)" : "")
                << ". The surface is left undefined.";
            unlock();
            return;
        }

        // One line per texture, not per mip: enough to name whatever was in
        // flight if a later stage still faults, without flooding the log.
        if (tl_compressed && mLevel == 0)
        {
            LogManager::getSingleton().stream()
                << "Trussline: block-compressed upload '" << mParent->getName() << "' "
                << PixelUtil::getFormatName(src.format) << " " << src.getWidth() << "x"
                << src.getHeight() << " -> " << PixelUtil::getFormatName(dst.format) << " "
                << tl_writes << "/" << tl_capacity << " byte(s).";
        }

        PixelUtil::bulkPixelConversion(src, dst);
        unlock();
    }]=])

string(FIND "${_source_src}" "${_blit_needle}" _blit_at)
if(_blit_at EQUAL -1)
    message(FATAL_ERROR
        "Cannot patch the Vulkan blit bounds: VulkanHardwarePixelBuffer::blitFromMemory in "
        "${_source} does not match the pinned OGRE version.")
endif()

string(REPLACE "${_blit_needle}" "${_blit_replacement}" _source_src "${_source_src}")

file(WRITE "${_source}" "${_source_src}")

message(STATUS "OGRE: Vulkan blit-bounds patch applied to ${_source}.")
