# Trussline — Android arm64 dependency superbuild
#
# One command builds every third-party dependency for arm64-v8a using the NDK
# CMake toolchain. Modeled on upstream's ror-dependencies meta-project
# (per-dependency BUILD_* options + ExternalProject), retargeted for Android.
#
# Why a superbuild instead of Conan: RoR's Conan setup is desktop-only, and
# several dependencies are OGRE-version-locked forks that aren't in any public
# package registry. See ROADMAP.md § 2.1.
#
# Usage:
#   cmake -S . -B build -G Ninja -DANDROID_NDK=/path/to/ndk
#   cmake --build build --parallel
#
# Version pins: taken from the **green desktop reference build** (2026-07-31), not
# from upstream's latest. That is deliberate. The entire point of ROADMAP § 2.0 was
# to produce a reference whose behaviour Android results are compared against, and
# that comparison is worthless if the two builds resolve different dependency
# versions. Where Android has to differ, the difference is called out inline.
#
# Cross-check with `conanfile.py` whenever either side moves.

cmake_minimum_required(VERSION 3.24)
project(trussline-android-deps LANGUAGES NONE)

include(ExternalProject)

# ---------------------------------------------------------------------------
# Target configuration
# ---------------------------------------------------------------------------

set(TL_ANDROID_ABI "arm64-v8a" CACHE STRING "Target ABI — arm64-v8a only (D-003)")
set(TL_ANDROID_API "26" CACHE STRING "Minimum API level (Android 8.0; D-003 prefers 29+)")
set(TL_SUPERBUILD_OUT "${CMAKE_BINARY_DIR}/out" CACHE PATH "Install prefix for all dependencies")

# arm64-v8a is the only SHIPPING ABI (D-003). x86_64 is allowed because the
# emulator is the primary development target while no physical device is
# reachable (D-013) — but it is loudly marked as non-shippable so an x86 build
# can never be mistaken for a release artifact. Any other ABI is an error.
if(TL_ANDROID_ABI STREQUAL "x86_64")
  message(WARNING
    "Building for x86_64: EMULATOR/DEVELOPMENT ONLY, never shipped. "
    "The emulator cannot validate Vulkan driver behavior, thermal throttling, "
    "or frame pacing, so nothing built here counts as Gate 1 evidence (D-013).")
  # Why x86_64 is not optional for emulator work, despite arm64 being the only
  # shipping ABI: the Android emulator runs system images that MATCH the host
  # architecture. On an x86_64 host an arm64 AVD fails outright with
  #   "Avd's CPU Architecture 'arm64' is not supported by the QEMU2 emulator on
  #    x86_64 host. System image must match the host architecture."
  # so there is no way to exercise the shipping ABI in an emulator here at all.
  # Any functional testing without physical hardware therefore has to be x86_64,
  # and every result from it carries the caveat above.
elseif(NOT TL_ANDROID_ABI STREQUAL "arm64-v8a")
  message(FATAL_ERROR
    "TL_ANDROID_ABI is '${TL_ANDROID_ABI}'. Only arm64-v8a (shipping) and "
    "x86_64 (emulator development) are supported. See D-003.")
endif()

if(NOT ANDROID_NDK)
  if(DEFINED ENV{ANDROID_NDK_HOME})
    set(ANDROID_NDK "$ENV{ANDROID_NDK_HOME}")
  elseif(DEFINED ENV{ANDROID_NDK_ROOT})
    set(ANDROID_NDK "$ENV{ANDROID_NDK_ROOT}")
  endif()
endif()

set(TL_TOOLCHAIN "${ANDROID_NDK}/build/cmake/android.toolchain.cmake")
if(NOT EXISTS "${TL_TOOLCHAIN}")
  message(FATAL_ERROR
    "NDK toolchain not found at:\n  ${TL_TOOLCHAIN}\n"
    "Pass -DANDROID_NDK=<path> or set ANDROID_NDK_HOME. See BUILDING-ANDROID.md.")
endif()

message(STATUS "Trussline deps -> ${TL_SUPERBUILD_OUT}")
message(STATUS "  ABI ${TL_ANDROID_ABI} / API ${TL_ANDROID_API} / NDK ${ANDROID_NDK}")

# Arguments every dependency inherits. Anything cross-compilation-related belongs
# here, not in individual ExternalProject_Add calls — divergence here is how you
# get one library built for the wrong ABI and a link error three hours later.
set(TL_COMMON_ARGS
  -DCMAKE_TOOLCHAIN_FILE:FILEPATH=${TL_TOOLCHAIN}
  -DANDROID_ABI:STRING=${TL_ANDROID_ABI}
  -DANDROID_PLATFORM:STRING=android-${TL_ANDROID_API}
  -DANDROID_STL:STRING=c++_shared
  -DCMAKE_BUILD_TYPE:STRING=${CMAKE_BUILD_TYPE}
  -DCMAKE_INSTALL_PREFIX:PATH=${TL_SUPERBUILD_OUT}
  -DCMAKE_PREFIX_PATH:PATH=${TL_SUPERBUILD_OUT}
  # CMAKE_PREFIX_PATH alone is not enough when cross-compiling. The NDK
  # toolchain sets CMAKE_FIND_ROOT_PATH_MODE_PACKAGE=ONLY so that find_package
  # cannot accidentally pick up host libraries - correct, but it also means our
  # own install prefix is invisible unless it is part of the find root. Without
  # these two lines, every OGRE-coupled dependency fails with "Could not find a
  # package configuration file provided by OGRE" even though OGREConfig.cmake
  # is sitting right there in the prefix.
  # All three modes, not just PACKAGE. Setting only PACKAGE gets far enough to
  # locate OGREConfig.cmake and then fails differently: find_package(ZLIB)
  # returns FALSE because find_library/find_path are still restricted to the
  # sysroot, so ZLIB::ZLIB never exists and OGRE's exported targets cannot
  # resolve it. BOTH means "search the find root AND the normal prefixes",
  # which is what lets CMAKE_PREFIX_PATH above actually do its job.
  -DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE:STRING=BOTH
  -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY:STRING=BOTH
  -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE:STRING=BOTH
  -DCMAKE_POSITION_INDEPENDENT_CODE:BOOL=ON
  -DBUILD_SHARED_LIBS:BOOL=OFF
)

# ---------------------------------------------------------------------------
# What to build
#
# OIS is absent by design: it is desktop-only and removed on Android (D-006).
# Input comes from GameActivity + the Game Controller library instead.
# ---------------------------------------------------------------------------

option(TL_BUILD_ZLIB        "Build zlib"                      ON)
# OFF, and it should stay OFF. OGRE 14 does not use zziplib: it bundles its own
# reader (kuba--/zip over miniz) at OgreMain/src/zip/ and includes <zip.h> from
# there. The only surviving zziplib mentions in OgreZip.cpp are stale comments.
# RoR's own sources reference zziplib nowhere; conanfile.py carries it purely as
# an `override=True` line to pin a transitive resolution on desktop.
#
# Leaving it on cost two Windows-host failures before this was noticed:
# find_package(UnixCommands REQUIRED) wanting cp/gzip/mv/rm, and then a symlink
# install step that needs Developer Mode or elevation. Both were avoidable by
# not building it at all. The flags below are kept for anyone who flips it on.
option(TL_BUILD_ZZIPLIB     "Build zziplib (NOT needed - OGRE 14 bundles its own zip reader)" OFF)
option(TL_BUILD_LIBPNG      "Build libpng"                    ON)
option(TL_BUILD_FREETYPE    "Build FreeType"                  ON)
option(TL_BUILD_CURL        "Build curl"                      ON)
option(TL_BUILD_OPENAL      "Build OpenAL Soft"               ON)
option(TL_BUILD_ANGELSCRIPT "Build AngelScript"               ON)
option(TL_BUILD_FMT         "Build fmt"                       ON)
option(TL_BUILD_RAPIDJSON   "Install RapidJSON (header-only)" ON)
option(TL_BUILD_OIS_HEADERS "Install OIS headers only (no impl - see D-006)" ON)
option(TL_BUILD_OGRE        "Build OGRE 14.x (Vulkan)"        ON)
option(TL_BUILD_PAGEDGEO    "Build PagedGeometry fork"        ON)
# Phase 5 retired MyGUI from Android. Keep the option as a bisect aid for old
# dependency trees, but clean superbuilds no longer fetch, patch or build it.
# Desktop retains MyGUI until the upstream-facing desktop UI is migrated.
option(TL_BUILD_MYGUI       "Build legacy MyGUI (Android default: off)" OFF)
option(TL_BUILD_CAELUM      "Build Caelum fork (replaced in Phase 6)" OFF)

# ExternalProject_Add's DEPENDS takes plain target names and is evaluated at
# configure time. It does NOT understand generator expressions - passing
# $<$<BOOL:${TL_BUILD_ZLIB}>:zlib> makes CMake look for a target literally
# named "$<$<BOOL:ON>:zlib>" and fail. Build the dependency lists as ordinary
# CMake lists instead.
set(TL_DEP_ZLIB     "")
set(TL_DEP_ZZIPLIB  "")
set(TL_DEP_FREETYPE "")
set(TL_DEP_LIBPNG   "")
set(TL_DEP_SHADERC  "")
if(TL_BUILD_ZLIB)
  set(TL_DEP_ZLIB zlib)
endif()
if(TL_BUILD_ZZIPLIB)
  set(TL_DEP_ZZIPLIB zziplib)
endif()
if(TL_BUILD_FREETYPE)
  set(TL_DEP_FREETYPE freetype)
endif()
if(TL_BUILD_LIBPNG)
  set(TL_DEP_LIBPNG libpng)
endif()
if(TL_BUILD_SHADERC)
  set(TL_DEP_SHADERC shaderc)
endif()

# ---------------------------------------------------------------------------
# Leaf libraries — no OGRE coupling, safe to build first and in any order
# ---------------------------------------------------------------------------

if(TL_BUILD_ZLIB)
  ExternalProject_Add(zlib
    GIT_REPOSITORY https://github.com/madler/zlib.git
    GIT_TAG        v1.3.2   # matches conanfile.py zlib/1.3.2
    GIT_SHALLOW    TRUE
    CMAKE_ARGS     ${TL_COMMON_ARGS}
  )
endif()

if(TL_BUILD_ZZIPLIB)
  ExternalProject_Add(zziplib
    GIT_REPOSITORY https://github.com/gdraheim/zziplib.git
    GIT_TAG        v0.13.78  # matches conanfile.py zziplib/0.13.78
    GIT_SHALLOW    TRUE
    DEPENDS        ${TL_DEP_ZLIB}
    CMAKE_ARGS     ${TL_COMMON_ARGS}
                   # OGRE needs exactly one thing from zziplib: the core zzip
                   # library, for reading .zip resource archives. Everything
                   # else is turned off - partly to shrink the build, and
                   # partly because several of those pieces call
                   # find_package(UnixCommands REQUIRED) and fail outright on a
                   # Windows host with "missing: CP GZIP MV RM". That is a
                   # host-tooling failure, not a cross-compilation one, and it
                   # would be an unpleasant thing to hit for the first time on
                   # a fresh developer machine.
                   -DZZIP_COMPAT:BOOL=OFF      # gates find_package(UnixCommands)
                   -DZZIP_PKGCONFIG:BOOL=OFF   # ditto
                   # ZZIP_LIBLATEST creates libzzip.a as a *symlink* to the
                   # versioned libzzip-0.13.a. Creating a symlink on Windows
                   # needs Developer Mode or elevation, so the build dies with
                   # "A required privilege is not held by the client". Off, so
                   # the versioned name is the only one produced - see the
                   # ZZip_LIBRARY hint passed to OGRE below.
                   -DZZIP_LIBLATEST:BOOL=OFF
                   -DZZIP_LIBTOOL:BOOL=OFF     # also emits versioned symlinks
                   -DZZIPDOCS:BOOL=OFF         # manpages/website; needs gzip
                   -DZZIPBINS:BOOL=OFF
                   -DZZIPWRAP:BOOL=OFF
                   -DZZIPMMAPPED:BOOL=OFF
                   -DZZIPFSEEKO:BOOL=OFF
                   -DZZIPTEST:BOOL=OFF
                   -DZZIPSDL:BOOL=OFF
                   -DBUILD_TESTS:BOOL=OFF
  )
endif()

if(TL_BUILD_LIBPNG)
  ExternalProject_Add(libpng
    GIT_REPOSITORY https://github.com/pnggroup/libpng.git
    GIT_TAG        v1.6.58   # matches conanfile.py libpng/1.6.58
    GIT_SHALLOW    TRUE
    DEPENDS        ${TL_DEP_ZLIB}
    CMAKE_ARGS     ${TL_COMMON_ARGS}
                   -DPNG_SHARED:BOOL=OFF
                   -DPNG_TESTS:BOOL=OFF
                   -DPNG_TOOLS:BOOL=OFF
  )
endif()

if(TL_BUILD_FREETYPE)
  # Required by OGRE's Overlay component for font rendering. Note this is one of
  # the few pins NOT fixed by the desktop reference - freetype arrives there as a
  # transitive Conan dependency of OGRE rather than an explicit require, so there
  # is no desktop version to match. Pinned to a recent stable release instead.
  ExternalProject_Add(freetype
    GIT_REPOSITORY https://github.com/freetype/freetype.git
    GIT_TAG        VER-2-13-3
    GIT_SHALLOW    TRUE
    DEPENDS        ${TL_DEP_ZLIB} ${TL_DEP_LIBPNG}
    CMAKE_ARGS     ${TL_COMMON_ARGS}
                   -DFT_DISABLE_HARFBUZZ:BOOL=ON
                   -DFT_DISABLE_BROTLI:BOOL=ON
                   -DFT_DISABLE_BZIP2:BOOL=ON
  )
endif()


# DECIDED (D-110, 2026-08-09) - Android does not build curl or a native TLS
# stack. HTTP/HTTPS comes from a Java-side transport called over JNI.
#
# History, kept because the reasoning is worth more than the conclusion. The
# scaffold's original comment ("use the NDK's system TLS") was wrong: the NDK
# ships no TLS library for native code, and curl's CMake defaults to OpenSSL, so
# it failed with "Could NOT find OpenSSL". Three ways out were recorded and left
# uncosted for a week:
#   1. Build OpenSSL for Android and match the desktop reference (openssl/3.6.3).
#   2. mbedTLS - clean CMake cross-compile, but diverges from the desktop
#      reference on a security-relevant component.
#   3. Java-side HTTP over JNI, dropping curl on Android entirely.
#
# Costing them against the actual call sites made it one-sided. The whole surface
# is three operations - GET->string, GET->file with progress, POST JSON->string -
# with no curl_multi, no CURLOPT_RESUME_FROM, no cookies, proxy or auth anywhere
# in the tree. And the call sites already set CURLSSLOPT_NATIVE_CA, i.e. "use the
# OS trust store": the JNI transport IS that on Android, with trust updates
# arriving via OS security patches, while OpenSSL would mean shipping a CA bundle
# in the APK and owning its freshness forever. Option 1 fights the code's stated
# intent; option 3 satisfies it for free and removes a TLS CVE stream from the
# shipped binary. Full reasoning and costs in DECISIONS.md D-110.
#
# Desktop is unaffected and keeps curl.
set(TL_ANDROID_TLS "none" CACHE STRING
    "Android TLS/HTTP backend. 'none' = JNI transport, no native TLS (D-110). \
'openssl' is the recorded fallback if resumable downloads force it.")

# Migrate pre-D-110 caches. A `set(... CACHE ...)` default does not overwrite an
# existing cache entry, so every build directory configured before 2026-08-09
# still holds "undecided" and would otherwise fall through to the unrecognised
# -value error below. Rewrite it instead of failing: the value it names no longer
# exists, and the decision it was waiting for has been made.
if(TL_ANDROID_TLS STREQUAL "undecided")
  message(STATUS
    "TL_ANDROID_TLS was 'undecided' in this cache (pre-D-110). Updating to "
    "'none' - the open decision it referred to is closed; see DECISIONS.md D-110.")
  set(TL_ANDROID_TLS "none" CACHE STRING "" FORCE)
endif()

if(TL_ANDROID_TLS STREQUAL "none")
  # Not a workaround and not a warning case: this is the decided configuration.
  # curl is absent by design, and the C++ side compiles without USE_CURL.
  if(TL_BUILD_CURL)
    message(STATUS
      "curl: not built for Android by design (D-110). HTTP/HTTPS is provided by "
      "the JNI transport; no native TLS stack ships in the APK.")
  endif()
  set(TL_BUILD_CURL OFF)
elseif(TL_ANDROID_TLS STREQUAL "openssl")
  # The recorded fallback. Not implemented - implementing it means adding an
  # OpenSSL ExternalProject and a CA-bundle story, per D-110's revisit trigger.
  message(FATAL_ERROR
    "TL_ANDROID_TLS=openssl is the recorded fallback in D-110 but is not "
    "implemented. Implementing it requires an OpenSSL ExternalProject plus a "
    "shipped CA bundle and a policy for keeping it current. Revisit D-110 "
    "before enabling this.")
elseif(TL_ANDROID_TLS STREQUAL "mbedtls")
  message(FATAL_ERROR
    "TL_ANDROID_TLS=mbedtls was rejected by D-110: it diverges from the desktop "
    "reference on a security-relevant component while solving nothing that the "
    "openssl fallback does not. Use 'none' (JNI transport) or revisit D-110.")
else()
  message(FATAL_ERROR
    "TL_ANDROID_TLS='${TL_ANDROID_TLS}' is not a recognised value. "
    "Use 'none' (decided, D-110) or 'openssl' (recorded fallback).")
endif()

if(TL_BUILD_CURL)
  ExternalProject_Add(curl
    GIT_REPOSITORY https://github.com/curl/curl.git
    GIT_TAG        curl-8_2_1   # matches conanfile.py libcurl/8.2.1 - deliberately not latest
    GIT_SHALLOW    TRUE
    DEPENDS        ${TL_DEP_ZLIB}
    CMAKE_ARGS     ${TL_COMMON_ARGS}
                   -DBUILD_CURL_EXE:BOOL=OFF
                   -DCURL_USE_LIBPSL:BOOL=OFF
  )
endif()

if(TL_BUILD_OPENAL)
  # Keep OpenAL Soft's mixing and 3D-audio logic, but route its Android device
  # backend through Oboe. Oboe selects AAudio on supported Android versions and
  # retains its own OpenSL compatibility fallback for older systems; OpenAL
  # Soft's direct OpenSL backend must not be compiled into the app (D-005).
  ExternalProject_Add(oboe-source
    GIT_REPOSITORY    https://github.com/google/oboe.git
    GIT_TAG           1.10.0
    GIT_SHALLOW       TRUE
    UPDATE_COMMAND    ""
    CONFIGURE_COMMAND ""
    BUILD_COMMAND     ""
    INSTALL_COMMAND   ""
  )
  ExternalProject_Get_Property(oboe-source SOURCE_DIR)
  set(TL_OBOE_SOURCE_DIR "${SOURCE_DIR}")

  ExternalProject_Add(openal-soft
    GIT_REPOSITORY https://github.com/kcat/openal-soft.git
    GIT_TAG        1.24.3   # matches conanfile.py openal-soft/1.24.3
    GIT_SHALLOW    TRUE
    DEPENDS        oboe-source
    CMAKE_ARGS     ${TL_COMMON_ARGS}
                   -DOBOE_SOURCE:PATH=${TL_OBOE_SOURCE_DIR}
                   -DALSOFT_BACKEND_OBOE:BOOL=ON
                   -DALSOFT_REQUIRE_OBOE:BOOL=ON
                   -DALSOFT_BACKEND_OPENSL:BOOL=OFF
                   -DALSOFT_EXAMPLES:BOOL=OFF
                   -DALSOFT_UTILS:BOOL=OFF
                   -DALSOFT_TESTS:BOOL=OFF
  )
endif()

if(TL_BUILD_ANGELSCRIPT)
  # Portable interpreted bytecode — no x86 JIT dependency, compiles clean for ARM.
  # Sandboxing is the real work, and it happens in Phase 8, not here.
  ExternalProject_Add(angelscript
    URL            https://www.angelcode.com/angelscript/sdk/files/angelscript_2.35.1.zip
    # matches conanfile.py angelscript/2.35.1
    SOURCE_SUBDIR  angelscript/projects/cmake
    # Upstream has no Android x86_64 configuration and degrades to
    # AS_MAX_PORTABILITY, where every native calling convention is rejected.
    # Emulator-only: arm64-v8a is unaffected. See the script.
    PATCH_COMMAND  ${CMAKE_COMMAND} -DAS_SRC=<SOURCE_DIR>
                   -P ${CMAKE_CURRENT_LIST_DIR}/angelscript-android-x64-patch.cmake
    CMAKE_ARGS     ${TL_COMMON_ARGS}
  )
endif()

if(TL_BUILD_OIS_HEADERS)
  # HEADERS ONLY. OIS has no Android backend and never will - D-006 removes it,
  # with input coming from GameActivity and the Game Controller library instead.
  #
  # But RoR's shared code is written against OIS *types*: 152 distinct KC_
  # keycodes across 25 files, because input.map bindings are parsed by name onto
  # that enum. Reproducing that by hand is 150-odd lines of magic numbers that
  # would silently diverge from the desktop build the first time anyone touched
  # them - and a keycode that maps to the wrong key is exactly the sort of bug
  # nobody finds by reading.
  #
  # So install the genuine headers and none of the implementation. They are pure
  # declarations with no platform code; the platform-specific parts live in
  # src/, which is not built here. OIS is zlib-licensed, which is GPLv3
  # compatible (see LEGAL.md).
  #
  # This satisfies the compiler, not the linker. Anything that actually calls
  # into OIS still has to be routed through the input abstraction - that is the
  # remaining ROADMAP 2.2 item, and it should stay visible as a link error
  # rather than being papered over with a stub that pretends input works.
  set(TL_OIS_VERSION 1.5.1)
  ExternalProject_Add(ois-headers
    GIT_REPOSITORY https://github.com/wgois/OIS.git
    GIT_TAG        v${TL_OIS_VERSION}
    GIT_SHALLOW    TRUE
    CONFIGURE_COMMAND ""
    BUILD_COMMAND     ""
    INSTALL_COMMAND   ${CMAKE_COMMAND} -E copy_directory
                      <SOURCE_DIR>/includes ${TL_SUPERBUILD_OUT}/include/OIS
              # OIS ships OISPrereqs.h.in, not OISPrereqs.h - its own CMake
              # expands the template. Since we never run that CMake, generate it
              # here; otherwise every OIS header fails on a missing include.
              COMMAND ${CMAKE_COMMAND}
                      -DTL_OIS_IN=<SOURCE_DIR>/includes/OISPrereqs.h.in
                      -DTL_OIS_OUT=${TL_SUPERBUILD_OUT}/include/OIS/OISPrereqs.h
                      -DTL_OIS_VERSION=${TL_OIS_VERSION}
                      -P ${CMAKE_CURRENT_SOURCE_DIR}/ois-prereqs.cmake
  )
endif()

if(TL_BUILD_RAPIDJSON)
  # Header-only, and the only REQUIRED dependency of the game that the leaf set
  # was missing. conanfile.py pins rapidjson/cci.20211112, which is a
  # conan-center snapshot of upstream master rather than a tagged release -
  # RapidJSON has not cut one since v1.1.0 in 2016, and that release is too old
  # to build cleanly with modern compilers. Pinned to a specific commit so this
  # cannot drift silently.
  ExternalProject_Add(rapidjson
    GIT_REPOSITORY https://github.com/Tencent/rapidjson.git
    GIT_TAG        ab1842a2dae061284c0a62dca1cc6d5e7e37e346
    # Skip submodules. RapidJSON's are gtest and a benchmark suite, needed only
    # by the tests we disable below - and "Failed to update submodules" aborts
    # the clone outright, so this is not merely an optimisation.
    GIT_SUBMODULES ""
    GIT_SUBMODULES_RECURSE FALSE
    CMAKE_ARGS     ${TL_COMMON_ARGS}
                   -DRAPIDJSON_BUILD_DOC:BOOL=OFF
                   -DRAPIDJSON_BUILD_EXAMPLES:BOOL=OFF
                   -DRAPIDJSON_BUILD_TESTS:BOOL=OFF
                   -DRAPIDJSON_BUILD_CXX11:BOOL=OFF
                   -DRAPIDJSON_BUILD_CXX17:BOOL=ON
  )
endif()

if(TL_BUILD_FMT)
  ExternalProject_Add(fmt
    GIT_REPOSITORY https://github.com/fmtlib/fmt.git
    GIT_TAG        12.1.0   # matches conanfile.py fmt/12.1.0
    GIT_SHALLOW    TRUE
    CMAKE_ARGS     ${TL_COMMON_ARGS} -DFMT_TEST:BOOL=OFF
  )
endif()

# ---------------------------------------------------------------------------
# shaderc / glslang — required by OGRE's GLSLang plugin, which is required by
# Vulkan. Not optional, and easy to miss.
# ---------------------------------------------------------------------------
#
# Vulkan consumes SPIR-V, not GLSL. RTSS emits GLSL, so something must compile
# it, and that something is Plugin_GLSLangProgramManager. Without it RTSS dies
# with "No program writer for language null" (Spike A, milestone 4).
#
# OGRE defaults OGRE_BUILD_PLUGIN_GLSLANG to the value of
# OGRE_BUILD_RENDERSYSTEM_VULKAN, and its own comment admits it has "no way to
# determine whether glslang is present" - so with Vulkan on it will simply try
# to build the plugin and fail if shaderc is missing. Supply it first.
#
# NDK 27 ships shaderc *sources* but no prebuilt libraries; older NDKs shipped
# the libs. It builds with ndk-build rather than CMake, hence the custom step.
# Link its transitive set explicitly when consuming it - libshaderc alone is
# not enough (libshaderc_util, libglslang, libSPIRV, libSPIRV-Tools-opt,
# libSPIRV-Tools, libOSDependent, libOGLCompiler, libHLSL).
option(TL_BUILD_SHADERC "Build shaderc from the NDK sources (needed for Vulkan)" ON)

if(TL_BUILD_SHADERC)
  set(TL_SHADERC_SRC "${ANDROID_NDK}/sources/third_party/shaderc")
  if(NOT EXISTS "${TL_SHADERC_SRC}")
    message(FATAL_ERROR
      "shaderc sources not found at:\n  ${TL_SHADERC_SRC}\n"
      "OGRE's GLSLang plugin cannot build without them, and Vulkan cannot run "
      "without that plugin. Check the NDK installation, or set "
      "-DTL_BUILD_SHADERC=OFF only if you are supplying shaderc yourself.")
  endif()

  if(CMAKE_HOST_WIN32)
    set(TL_NDK_BUILD "${ANDROID_NDK}/ndk-build.cmd")
  else()
    set(TL_NDK_BUILD "${ANDROID_NDK}/ndk-build")
  endif()

  # Build target is `libshaderc`, NOT `libshaderc_combined`.
  #
  # libshaderc_combined merges the static libraries with an llvm-ar MRI script
  # that Android.mk generates via:
  #     @echo "create libshaderc_combined.a" > $(1)/combine.ar
  # On a Windows host cmd's echo writes the quotes literally, so llvm-ar reads
  # the first token as `"create` and dies with:
  #     llvm-ar.exe: error: script line 1: unknown command: "create
  # That is an NDK bug on Windows, not something we can configure around, and
  # patching a file inside the installed NDK is not acceptable.
  #
  # Building `libshaderc` instead produces the same set as separate archives,
  # which is what Spike A linked anyway - its recipe already says to link the
  # transitive set explicitly rather than rely on the combined archive.
  #
  # ndk-build puts static libraries under NDK_OUT/local/<abi>/, not in
  # NDK_LIBS_OUT (that is for shared libs), so the install step collects them
  # from there.
  # Copy the sources out of the NDK before building them, rather than building
  # in place. Two reasons, both learned the hard way:
  #
  #   1. BUILD_IN_SOURCE writes obj/ and libs/ into the NDK installation
  #      itself. Polluting a shared, version-pinned toolchain directory is bad
  #      on its own, and it is not ours to write to.
  #   2. That state is not ABI-aware, so after an arm64 build an x86_64 build
  #      reports "make: Nothing to be done for 'libshaderc'" and installs
  #      nothing - a silent, confusing failure that looks like a missing
  #      library rather than a stale-state problem.
  #
  # A private per-ABI copy makes each configuration independent.
  #
  # ...but that copy has to land somewhere GNU make can address. ndk-build is a
  # make wrapper, and make cannot represent a path containing a space in a
  # target or prerequisite. The resulting error is a riddle:
  #
  #     Android NDK: Your APP_BUILD_SCRIPT points to an unknown file:
  #     C:/Users/.../Rigs Port/.../shaderc-src/Android.mk
  #
  # naming a file that is demonstrably present. Nothing mentions spaces. Worse,
  # copying out of the NDK is exactly what exposes it - the NDK's own install
  # path has no space, so the in-source build this replaced could never hit it.
  #
  # Prefer the volume's 8.3 short name: space-free by construction, and it keeps
  # the staging tree inside the build directory. If 8.3 names are disabled on
  # the volume, fall back to TEMP. If that also contains a space, stop with an
  # explanation instead of handing the developer the unknown-file riddle.
  set(TL_SHADERC_ROOT "${CMAKE_BINARY_DIR}")

  if(TL_SHADERC_ROOT MATCHES " ")
    file(TO_NATIVE_PATH "${CMAKE_BINARY_DIR}" _tl_native)
    execute_process(
      COMMAND cmd /c "for %I in (\"${_tl_native}\") do @echo %~sI"
      OUTPUT_VARIABLE _tl_short
      OUTPUT_STRIP_TRAILING_WHITESPACE
      ERROR_QUIET)
    string(REPLACE "\\" "/" _tl_short "${_tl_short}")

    if(_tl_short AND NOT _tl_short MATCHES " ")
      set(TL_SHADERC_ROOT "${_tl_short}")
      message(STATUS "  shaderc: staging via 8.3 short path (build dir has a space)")
    else()
      file(TO_CMAKE_PATH "$ENV{TEMP}" _tl_temp)
      if(_tl_temp AND NOT _tl_temp MATCHES " ")
        set(TL_SHADERC_ROOT "${_tl_temp}/trussline-shaderc-${TL_ANDROID_ABI}")
        message(STATUS "  shaderc: staging under TEMP (build dir has a space, no 8.3 names)")
      else()
        message(FATAL_ERROR
          "The build directory contains a space:\n  ${CMAKE_BINARY_DIR}\n"
          "shaderc is built by ndk-build, which is GNU make, which cannot handle "
          "spaces in paths. 8.3 short names appear to be disabled on this volume "
          "and TEMP is unusable too.\n"
          "Build from a path without spaces, or pass -DTL_BUILD_SHADERC=OFF and "
          "supply shaderc yourself.")
      endif()
    endif()
  endif()

  set(TL_SHADERC_OBJ  "${TL_SHADERC_ROOT}/shaderc-obj")
  set(TL_SHADERC_WORK "${TL_SHADERC_ROOT}/shaderc-src")

  ExternalProject_Add(shaderc
    DOWNLOAD_COMMAND  ${CMAKE_COMMAND} -E copy_directory
                      "${TL_SHADERC_SRC}" "${TL_SHADERC_WORK}"
    CONFIGURE_COMMAND ""
    BUILD_IN_SOURCE   TRUE
    SOURCE_DIR        "${TL_SHADERC_WORK}"
    BUILD_COMMAND     "${TL_NDK_BUILD}"
                      NDK_PROJECT_PATH=null
                      APP_BUILD_SCRIPT=${TL_SHADERC_WORK}/Android.mk
                      APP_STL=c++_shared
                      APP_ABI=${TL_ANDROID_ABI}
                      APP_PLATFORM=android-${TL_ANDROID_API}
                      # Both output paths must stay under the space-free root -
                      # every path handed to ndk-build ends up in a make rule.
                      # Nothing reads NDK_LIBS_OUT (it collects *shared*
                      # libraries and every shaderc module here is static); the
                      # install step below takes the archives from NDK_OUT.
                      NDK_LIBS_OUT=${TL_SHADERC_ROOT}/shaderc-libs
                      NDK_OUT=${TL_SHADERC_OBJ}
                      # ndk-build builds by LOCAL_MODULE name, and every module
                      # is named explicitly here for two reasons.
                      #
                      # First, the module is 'shaderc', not 'libshaderc'.
                      # Asking for 'libshaderc' produces 'make: Nothing to be
                      # done', which reads as an up-to-date build rather than a
                      # target that does not exist - so it fails silently and
                      # installs nothing.
                      #
                      # Second, asking for 'shaderc' alone builds only
                      # libshaderc.a. Its static dependencies are separate
                      # ndk-build modules and are not pulled in transitively,
                      # so the link would later fail on missing glslang and
                      # SPIRV symbols. This is the full set that Spike A found
                      # it had to link.
                      shaderc
                      shaderc_util
                      glslang
                      OSDependent
                      OGLCompiler
                      HLSL
                      SPIRV
                      SPIRV-Tools
                      SPIRV-Tools-opt
    INSTALL_COMMAND   ${CMAKE_COMMAND} -E make_directory ${TL_SUPERBUILD_OUT}/lib
              COMMAND ${CMAKE_COMMAND} -E copy_directory
                      ${TL_SHADERC_OBJ}/local/${TL_ANDROID_ABI}
                      ${TL_SUPERBUILD_OUT}/lib
              COMMAND ${CMAKE_COMMAND} -E copy_directory
                      ${TL_SHADERC_WORK}/libshaderc/include
                      ${TL_SUPERBUILD_OUT}/include
  )
endif()

# ---------------------------------------------------------------------------
# OGRE — the load-bearing one
# ---------------------------------------------------------------------------

if(TL_BUILD_OGRE)
  # Vulkan only (D-002/D-003). GLES3 is unmaintained on Android and driver-buggy.
  # Nothing here enables Cg: it does not exist on ARM, and eliminating Cg *content*
  # is separate work in Phase 3.2.
  ExternalProject_Add(ogre
    GIT_REPOSITORY https://github.com/OGRECave/ogre.git
    GIT_TAG        v14.5.2   # SETTLED by § 2.0 - the version the desktop reference runs on
    GIT_SHALLOW    TRUE
    DEPENDS        ${TL_DEP_ZZIPLIB} ${TL_DEP_FREETYPE} ${TL_DEP_SHADERC}
    # OGRE has Android pre-rotation support written but disabled. Leaving it
    # disabled makes SurfaceFlinger rotate every frame; enabling it verbatim
    # mismatches the swapchain, depth attachment and logical camera aspect.
    # Keep the fix pinned and reproducible with the dependency (R-25).
    PATCH_COMMAND  ${CMAKE_COMMAND} -DOGRE_SRC=<SOURCE_DIR>
                   -P ${CMAKE_CURRENT_LIST_DIR}/ogre-vulkan-prerotation-patch.cmake
      COMMAND        ${CMAKE_COMMAND} -DOGRE_SRC=<SOURCE_DIR>
                     -P ${CMAKE_CURRENT_LIST_DIR}/ogre-vulkan-lifecycle-patch.cmake
      COMMAND        ${CMAKE_COMMAND} -DOGRE_SRC=<SOURCE_DIR>
                     -P ${CMAKE_CURRENT_LIST_DIR}/ogre-vulkan-swappy-patch.cmake
      COMMAND        ${CMAKE_COMMAND} -DOGRE_SRC=<SOURCE_DIR>
                     -P ${CMAKE_CURRENT_LIST_DIR}/ogre-vulkan-image-fence-patch.cmake
      COMMAND        ${CMAKE_COMMAND} -DOGRE_SRC=<SOURCE_DIR>
                     -P ${CMAKE_CURRENT_LIST_DIR}/ogre-shadow-projector-lifetime-patch.cmake
      COMMAND        ${CMAKE_COMMAND} -DOGRE_SRC=<SOURCE_DIR>
                     -P ${CMAKE_CURRENT_LIST_DIR}/ogre-prefer-compressed-texture-patch.cmake
      COMMAND        ${CMAKE_COMMAND} -DOGRE_SRC=<SOURCE_DIR>
                     -P ${CMAKE_CURRENT_LIST_DIR}/ogre-compressed-texture-owner-group-patch.cmake
      COMMAND        ${CMAKE_COMMAND} -DOGRE_SRC=<SOURCE_DIR>
                     -P ${CMAKE_CURRENT_LIST_DIR}/ogre-solids-organisation-patch.cmake
      COMMAND        ${CMAKE_COMMAND} -DOGRE_SRC=<SOURCE_DIR>
                     -P ${CMAKE_CURRENT_LIST_DIR}/ogre-vulkan-blit-bounds-patch.cmake
      CMAKE_ARGS     ${TL_COMMON_ARGS}
                   -DOGRE_BUILD_RENDERSYSTEM_VULKAN:BOOL=ON
                   -DOGRE_BUILD_RENDERSYSTEM_GLES2:BOOL=OFF
                   -DOGRE_BUILD_RENDERSYSTEM_GL:BOOL=OFF
                   -DOGRE_BUILD_RENDERSYSTEM_GL3PLUS:BOOL=OFF
                   # GLSL -> SPIR-V. Vulkan is unusable without it; stated
                   # explicitly rather than inherited from the Vulkan default,
                   # because the failure mode is a confusing RTSS error rather
                   # than a missing-plugin one.
                   -DOGRE_BUILD_PLUGIN_GLSLANG:BOOL=ON
                   # Cg must never be built for Android. It does not exist on
                   # ARM, and it is a GPLv3 compatibility violation besides
                   # (LEGAL.md, AGENTS.md constraint 3). Verified 2026-07-31
                   # that the game runs with Cg entirely absent (V-17).
                   -DOGRE_BUILD_PLUGIN_CG:BOOL=OFF
                   # Match the desktop reference, which has this defined in its
                   # OgreBuildSettings.h. OGRE's CMake defaults it FALSE, so
                   # leaving it out silently produced an OGRE whose Camera has
                   # no setPosition/setDirection/setOrientation/getPosition -
                   # RoR uses all four, and the Android build failed with "no
                   # member named 'setPosition' in 'Ogre::Camera'" while
                   # desktop was perfectly green. Precisely the divergence the
                   # match-the-reference rule exists to prevent.
                   #
                   # TODO(debt): upstream marks this [DEPRECATED]. The real fix
                   # is attaching cameras and lights to SceneNodes rather than
                   # positioning them directly. Until then we are pinned to a
                   # deprecated OGRE option, and it will eventually be removed.
                   -DOGRE_NODELESS_POSITIONING:BOOL=ON
                   -DOGRE_BUILD_COMPONENT_RTSHADERSYSTEM:BOOL=ON
                   -DOGRE_BUILD_COMPONENT_TERRAIN:BOOL=ON
                   -DOGRE_BUILD_COMPONENT_OVERLAY:BOOL=ON
                   -DOGRE_BUILD_COMPONENT_BITES:BOOL=OFF
                   # Everything below is pinned OFF so the build is
                   # deterministic rather than a function of what happens to be
                   # findable on the machine.
                   #
                   # This is not hypothetical tidiness: the arm64 and x86_64
                   # builds silently diverged. x86_64 picked up Bullet and SDL2
                   # that arm64 had not, which then broke PagedGeometry and
                   # MyGUI with "Could not find a package configuration file
                   # provided by SDL2" - a failure in a *consumer*, caused by
                   # what OGRE happened to auto-detect. Two ABIs of the same
                   # pinned version must produce the same OGRE.
                   -DOGRE_BUILD_DEPENDENCIES:BOOL=OFF
                   -DOGRE_BUILD_COMPONENT_BULLET:BOOL=OFF
                   -DOGRE_BUILD_COMPONENT_VOLUME:BOOL=OFF
                   -DOGRE_BUILD_COMPONENT_PROPERTY:BOOL=OFF
                   -DOGRE_BUILD_PLUGIN_ASSIMP:BOOL=OFF
                   -DOGRE_BUILD_PLUGIN_DOT_SCENE:BOOL=OFF
                   -DOGRE_BUILD_PLUGIN_BSP:BOOL=OFF
                   -DOGRE_BUILD_PLUGIN_PCZ:BOOL=OFF
                   -DOGRE_BUILD_SAMPLES:BOOL=OFF
                   -DOGRE_BUILD_TOOLS:BOOL=OFF
                   -DOGRE_BUILD_TESTS:BOOL=OFF
                   -DOGRE_INSTALL_SAMPLES:BOOL=OFF
                   -DOGRE_RESOURCEMANAGER_STRICT:STRING=0
  )
endif()

# ---------------------------------------------------------------------------
# OGRE's own media — must be packaged into the APK, not just built
# ---------------------------------------------------------------------------
#
# Discovered the hard way in § 2.0 (R-22). OGRE 14 no longer builds these in
# C++; it loads them from script and, in at least one case, dereferences the
# result **without a null check** - a missing Ogre/TextureShadowCaster is an
# access violation inside setShadowTechnique, not an error message.
#
# Three directories from the OGRE install tree have to reach the device:
#   Media/Main        - Shadow.material, OgreUnifiedShader.h (RTSS shaders
#                       #include it), shadow extrusion programs
#   Media/Terrain     - TerrainTransforms.glsl, TerrainSurface.glsl; the stock
#                       terrain generator fails without them
#   Media/RTShaderLib - the RTSS shader library, ~20 files incl.
#                       SGXLib_IntegratedPSSM.glsl
#
# On desktop these ship as resources/ogre_media/ and resources/rtshader/. The
# Android asset-delivery seam (ROADMAP § 3.1) must carry the same set, and it
# must be re-vendored whenever the OGRE pin above moves.

# ---------------------------------------------------------------------------
# OGRE-coupled plugins — must build AFTER ogre, and against the same version
# ---------------------------------------------------------------------------
#
# These all need the OGREConfig dependency shim; see ogre-deps-shim.cmake for
# why. Anything that calls find_package(OGRE) needs it, including the Trussline
# app itself once § 2.2 starts cross-compiling the game.
set(TL_OGRE_CONSUMER_ARGS
  ${TL_COMMON_ARGS}
  -DCMAKE_PROJECT_INCLUDE:FILEPATH=${CMAKE_CURRENT_SOURCE_DIR}/ogre-deps-shim.cmake
)

if(TL_BUILD_PAGEDGEO)
  ExternalProject_Add(pagedgeometry
    # OGRECave's, NOT RigsOfRods'. The RoR fork's master is stale against
    # OGRE 14 - it still switches on VET_COLOUR_ARGB and VET_COLOUR_ABGR as
    # distinct values (OGRE 14 collapsed both to 30, so the switch is a
    # duplicate-case error) and calls the removed Ogre::Log::getLogDetail.
    #
    # The desktop reference resolves ogre3d-pagedgeometry/2025.10, and unpacking
    # that package shows it is built from OGRECave/ogre-pagedgeometry - its
    # sources contain no VET_COLOUR references at all. Matching the reference
    # here means matching the repository too, not just the version string.
    #
    # TODO(fork): point at the Trussline fork once it exists.
    GIT_REPOSITORY https://github.com/OGRECave/ogre-pagedgeometry.git
    GIT_TAG        master
    GIT_SHALLOW    TRUE
    DEPENDS        ogre
    CMAKE_ARGS     ${TL_OGRE_CONSUMER_ARGS}
  )
endif()

if(TL_BUILD_MYGUI)
  ExternalProject_Add(mygui
    GIT_REPOSITORY https://github.com/MyGUI/mygui.git
    GIT_TAG        MyGUI3.4.3   # matches conanfile.py mygui/3.4.3 - 3.4.0 does NOT build against OGRE 14
    GIT_SHALLOW    TRUE
    DEPENDS        ogre
    # MyGUI does not know OGRE's Vulkan shader language and throws during
    # GUIManager construction without it. See the script for the full reasoning;
    # the visible symptom is a bare SIGABRT with no message.
    PATCH_COMMAND  ${CMAKE_COMMAND} -DMYGUI_SRC=<SOURCE_DIR>
                   -P ${CMAKE_CURRENT_LIST_DIR}/mygui-glslang-patch.cmake
    COMMAND        ${CMAKE_COMMAND} -DMYGUI_SRC=<SOURCE_DIR>
                   -P ${CMAKE_CURRENT_LIST_DIR}/mygui-ogre-texture-lock-patch.cmake
    CMAKE_ARGS     ${TL_OGRE_CONSUMER_ARGS}
                   -DMYGUI_RENDERSYSTEM:STRING=3   # Ogre platform
                   # MyGUI does not honour BUILD_SHARED_LIBS - it has its own
                   # switch, and defaults to shared. Left alone it builds
                   # libMyGUIEngine.so and then fails to link with undefined
                   # png_* symbols, because a shared library must resolve
                   # everything at link time while a static one defers to the
                   # final executable. Static also matches the rest of the tree
                   # and avoids shipping another .so in the APK.
                   -DMYGUI_STATIC:BOOL=ON
                   -DMYGUI_BUILD_DEMOS:BOOL=OFF
                   -DMYGUI_BUILD_TOOLS:BOOL=OFF
                   -DMYGUI_BUILD_PLUGINS:BOOL=OFF
                   -DMYGUI_BUILD_WRAPPER:BOOL=OFF
                   -DMYGUI_BUILD_DOCS:BOOL=OFF
                   -DMYGUI_BUILD_UNITTESTS:BOOL=OFF
                   -DMYGUI_BUILD_TEST_APP:BOOL=OFF
  )
endif()

if(TL_BUILD_CAELUM)
  # Left OFF by default: Caelum is LGPLv3 (a licensing liability, see RISKS track A),
  # it is Cg-exclusive, and Phase 6 replaces it with a modern PBR sky. Upstream is
  # independently moving to SkyX for the same reason (PR #3380).
  ExternalProject_Add(caelum
    GIT_REPOSITORY https://github.com/RigsOfRods/ogre-caelum.git
    GIT_TAG        master
    GIT_SHALLOW    TRUE
    DEPENDS        ogre
    CMAKE_ARGS     ${TL_OGRE_CONSUMER_ARGS}
  )
endif()

# ---------------------------------------------------------------------------
# License manifest — feeds the licensing cross-cutting track (ROADMAP track A).
# A dependency without a recorded license is a shipping blocker, not a footnote.
# ---------------------------------------------------------------------------
# TODO(fork): emit a generated manifest of every built dependency + its license
# file as a post-build step, so Phase 9's compliance audit is mechanical.
