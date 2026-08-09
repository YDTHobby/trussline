# --- Threading support (still needed for GCC even with C++11)
set(CMAKE_THREAD_PREFER_PTHREAD YES)
find_package(Threads REQUIRED)

# --- Ogre 3D graphics engine ---
#
# Was `find_package(OGRE 1.11 ...)`. OGRE's own OGREConfigVersion.cmake matches
# on major version, so asking for 1.11 REJECTS 14.5.2 outright:
#
#   Could not find a configuration file for package "OGRE" that is compatible
#   with requested version "1.11"
#     ... OGREConfig.cmake, version: 14.5.2
#
# Requesting 14 pins us to the major version we actually target (Phase 2.0), and
# will loudly reject a stale 1.x install rather than silently half-configuring.
#
# Bites is desktop-only for us. It is OgreBites, the sample framework, and the
# only thing RoR takes from it is WindowEventUtilities::messagePump() - which is
# desktop window-system plumbing with no meaning on Android, where the event
# loop belongs to GameActivity. The Android superbuild builds OGRE with
# OGRE_BUILD_COMPONENT_BITES=OFF, so requiring it here would fail the configure
# outright.
# OGRE's installed OGREConfig.cmake calls no find_dependency() at all, yet the
# targets it exports name ZLIB::ZLIB, PNG::PNG and Freetype::Freetype in their
# INTERFACE_LINK_LIBRARIES. Any consumer that has not already found those dies
# inside OgreTargets.cmake with "the link interface of target Codec_STBI
# contains ZLIB::ZLIB but the target was not found".
#
# On desktop this is usually masked: Conan or a system package happens to have
# defined the targets first. Cross-compiling removes that accident, so find
# them explicitly here. QUIET because a configuration that genuinely does not
# pull in one of them should not be blocked by it.
# (The Android superbuild applies the same shim to its own OGRE-coupled
# dependencies - see android/superbuild/ogre-deps-shim.cmake.)
find_package(ZLIB QUIET)
find_package(PNG QUIET)
find_package(Freetype QUIET)

set(ROR_OGRE_COMPONENTS Overlay Paging RTShaderSystem MeshLodGenerator Terrain)
if(NOT ANDROID)
    list(APPEND ROR_OGRE_COMPONENTS Bites)
endif()
find_package(OGRE 14 REQUIRED COMPONENTS ${ROR_OGRE_COMPONENTS})

# Repoint OGRE's GLSLang plugin at the shaderc we actually built.
#
# OGRE's PlugIns/GLSLang/CMakeLists.txt hardcodes, for ANDROID, the path
#
#   ${ANDROID_NDK}/sources/third_party/shaderc/libs/c++_static/${ANDROID_ABI}/libshaderc.a
#
# with no variable to override it. That was the layout of older NDKs, which
# shipped shaderc *prebuilt*. NDK 27 ships only the sources, so the file does not
# exist and the superbuild compiles shaderc itself (see android/superbuild).
#
# Nothing catches this when OGRE is built: a static library's link interface is
# recorded, never resolved, so OGRE installs a target pointing at a file that has
# never existed. It surfaces only when something finally links the plugin - here -
# as ninja complaining about a missing input with "no known rule to make it",
# which reads like a broken build directory rather than a bad dependency.
#
# Fixed here rather than by patching OGRE, and certainly not by writing the
# expected file into the NDK: R-23's rule is that NDK-layout assumptions get
# worked around in our own build files, where the reason can be written down.
if(ANDROID AND TARGET Plugin_GLSLangProgramManager)
    # Static link order matters: consumers before providers.
    set(ROR_SHADERC_LIBS "")
    foreach(_lib shaderc shaderc_util glslang SPIRV SPIRV-Tools-opt SPIRV-Tools OSDependent OGLCompiler HLSL)
        find_library(ROR_SHADERC_${_lib} NAMES ${_lib})
        if(ROR_SHADERC_${_lib})
            list(APPEND ROR_SHADERC_LIBS ${ROR_SHADERC_${_lib}})
        endif()
    endforeach()

    if(NOT ROR_SHADERC_LIBS)
        message(FATAL_ERROR
            "OGRE's GLSLang plugin is present but no shaderc libraries were found "
            "on CMAKE_PREFIX_PATH. Vulkan cannot compile shaders without it. Build "
            "the superbuild for this ABI, or pass -DTL_BUILD_SHADERC=OFF and supply "
            "shaderc yourself.")
    endif()

    set_target_properties(Plugin_GLSLangProgramManager PROPERTIES
        INTERFACE_LINK_LIBRARIES "OgreMain;${ROR_SHADERC_LIBS}")
    message(STATUS "GLSLang plugin repointed at the superbuild's shaderc")
endif()

# --- Object Oriented Input System ---
#
# OIS is removed on Android (D-006), not stubbed at the library level: it is a
# desktop input library with no Android backend, and input there comes from
# GameActivity plus the Game Controller library instead. The C++ side is
# abstracted behind an input interface in ROADMAP § 2.2; this just stops CMake
# from demanding a library that will never exist for the target.
if(ANDROID)
    set(ROR_USE_OIS OFF)

    # Headers only, deliberately. RoR's shared code is written against OIS
    # *types* - 152 distinct KC_ keycodes across 25 files, because input.map
    # bindings are parsed by name onto that enum - so the declarations have to
    # exist for the code to compile even though the library never will. The
    # superbuild installs them (see its ois-headers target) without any of the
    # platform implementation.
    #
    # Nothing links against OIS here. Calls into it must be routed through the
    # input abstraction instead, and until that exists they should surface as
    # link errors rather than be hidden behind a stub that pretends input works.
    find_path(ROR_OIS_INCLUDE_DIR NAMES OIS.h PATH_SUFFIXES OIS)
    if(ROR_OIS_INCLUDE_DIR)
        message(STATUS "OIS headers (no implementation): ${ROR_OIS_INCLUDE_DIR}")
    else()
        message(FATAL_ERROR
            "OIS headers not found. The Android build needs the declarations even "
            "though it never links the library - build the superbuild's "
            "'ois-headers' target, or pass -DROR_OIS_INCLUDE_DIR=<dir>.")
    endif()
else()
    find_package(OIS REQUIRED)
    set(ROR_USE_OIS ON)
endif()

# --- MyGUI - graphical user inferface ---
#
# Replacement-bound in Phase 5 (touch UI), and the Android superbuild leaves it
# OFF under the stub-first policy. Optional on Android so the rest of the tree
# can be brought up before the UI question is settled; still REQUIRED on
# desktop, where the reference build genuinely depends on it.
if(ANDROID)
    # Phase 5 uses Dear ImGui for both the touch-first front end and in-sim UI.
    # Do not even discover MyGUI on Android: keeping a target visible here can
    # accidentally reintroduce its static engine and Ogre adapter at link time.
    set(ROR_USE_MYGUI OFF)
else()
    find_package(MyGUI REQUIRED)
    set(ROR_USE_MYGUI ON)
endif()

# --- fmt - A modern formatting library  ---
find_package(fmt REQUIRED)

# --- RapidJSON - JSON parser/generator ---
find_package(RapidJSON REQUIRED)

# Components

# --- OpenAL - audio library ---
find_package(OpenAL)
cmake_dependent_option(ROR_USE_OPENAL "use OPENAL" ON "OPENAL_FOUND" OFF)

# --- Discord RPC -- Rich Presence for discord ---
find_package(discord_rpc)
cmake_dependent_option(ROR_USE_DISCORD_RPC "use discord-rpc" ON "discord_rpc_FOUND" OFF)

# --- SocketW - networking library ---
find_package(SocketW)
cmake_dependent_option(ROR_USE_SOCKETW "use SOCKETW" ON "TARGET SocketW::SocketW" OFF)
if(TARGET SocketW::SocketW)
    # Fix to find SocketW+OpenSSL
    find_package(OpenSSL QUIET)
endif()

# --- AngelScript - scripting interface ---
find_package(Angelscript)
cmake_dependent_option(ROR_USE_ANGELSCRIPT "use angelscript" ON "TARGET Angelscript::angelscript" OFF)

# --- cURL ---
find_package(CURL)
cmake_dependent_option(ROR_USE_CURL "use curl" ON "CURL_FOUND" OFF)

# --- Caelum: removed in Phase 6.3 ---
# Replaced by the owned procedural sky in `source/main/gfx/SkyManager`. Caelum
# was LGPLv3 and shipped eight Cg shaders; Cg cannot be linked into a GPLv3
# binary on Android at all (AGENTS.md hard constraint 3), so it had to go rather
# than be ported. See DECISIONS.md V-130 and RISKS.md R-28 for why the SkyX
# route was abandoned in favour of writing our own.

# --- PagedGeometry -- Ogre addon ---
find_package(PagedGeometry)
cmake_dependent_option(ROR_USE_PAGED "use pagedgeometry" ON "TARGET PagedGeometry::PagedGeometry" OFF)
