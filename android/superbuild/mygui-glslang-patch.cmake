# Teach MyGUI's Ogre platform about OGRE's "glslang" shader language.
#
# WHY THIS EXISTS
#
# MyGUI 3.4.3 picks its shader language like this
# (Platforms/Ogre/OgrePlatform/src/MyGUI_OgreRenderManager.cpp):
#
#     if      isLanguageSupported("glsl")   return "glsl";
#     else if isLanguageSupported("glsles") return "glsles";
#     else if isLanguageSupported("hlsl")   return "hlsl";
#     MYGUI_EXCEPT("No supported shader was found. ...");
#
# OGRE's Vulkan render system registers its high-level language as "glslang"
# (PlugIns/GLSLang, sLanguageName = "glslang") and registers none of the three
# MyGUI knows. So on Vulkan the final line always runs, and MyGUI throws from
# inside OgreRenderManager::initialise() during GUIManager construction. The
# exception is not caught anywhere on the way out, so the app does not report a
# UI error - it aborts, and logcat shows only SIGABRT in __cxa_throw with no
# message at all.
#
# The return value is used for two things: the OGRE language name passed to
# createProgram(), and the file extension of the shader source. Adding a
# "glslang" branch therefore also requires MyGUI_Ogre_VP.glslang and
# MyGUI_Ogre_FP.glslang to exist, which resources/mygui/ now provides.
#
# Patched here rather than carried as a fork because it is four lines against an
# upstream that is already pinned, and because MyGUI is replacement-bound on
# Android anyway (ROADMAP Phase 5, R-07) - a fork would be maintained for
# something scheduled for deletion.
#
# Invoked as: cmake -DMYGUI_SRC=<dir> -P mygui-glslang-patch.cmake

if(NOT DEFINED MYGUI_SRC)
    message(FATAL_ERROR "MYGUI_SRC must be set.")
endif()

set(_file "${MYGUI_SRC}/Platforms/Ogre/OgrePlatform/src/MyGUI_OgreRenderManager.cpp")

if(NOT EXISTS "${_file}")
    message(FATAL_ERROR
        "Cannot patch MyGUI: ${_file} does not exist. The upstream layout has "
        "probably changed - check the pinned tag in android/superbuild/CMakeLists.txt.")
endif()

file(READ "${_file}" _src)

# Idempotent: ExternalProject re-runs the patch step whenever its stamp is
# invalidated, and applying this twice would produce unreachable duplicate code.
if(_src MATCHES "glslang")
    message(STATUS "MyGUI: glslang support already present, nothing to patch.")
    return()
endif()

set(_needle "\t\tif (Ogre::HighLevelGpuProgramManager::getSingleton().isLanguageSupported(\"glsl\"))")

if(NOT _src MATCHES "isLanguageSupported\\(\"glsl\"\\)")
    message(FATAL_ERROR
        "Cannot patch MyGUI: getShaderExtension() does not look the way this "
        "patch expects. Re-read the upstream source before changing the pin.")
endif()

# Checked first, not last: when both are somehow available, glslang is the one
# that works under Vulkan, and Vulkan is the only backend Android has.
set(_replacement
"\t\t// Trussline: OGRE's Vulkan render system registers its shader language as\n\
\t\t// \"glslang\" and none of the three below. Checked first because Vulkan is\n\
\t\t// the only backend on Android, and because a build that has both should\n\
\t\t// prefer the one that can actually run there. Requires\n\
\t\t// MyGUI_Ogre_{VP,FP}.glslang - the return value is used as the source file\n\
\t\t// extension as well as the language name.\n\
\t\tif (Ogre::HighLevelGpuProgramManager::getSingleton().isLanguageSupported(\"glslang\"))\n\
\t\t\treturn \"glslang\";\n\
\t\telse if (Ogre::HighLevelGpuProgramManager::getSingleton().isLanguageSupported(\"glsl\"))")

string(REPLACE "${_needle}" "${_replacement}" _patched "${_src}")

if(_patched STREQUAL _src)
    message(FATAL_ERROR
        "Cannot patch MyGUI: the expected line was not matched exactly (whitespace "
        "differences are the usual cause). File: ${_file}")
endif()

file(WRITE "${_file}" "${_patched}")
message(STATUS "MyGUI: patched getShaderExtension() to accept OGRE's glslang language.")
