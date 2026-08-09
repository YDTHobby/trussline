# Give AngelScript an Android x86_64 case, which upstream 2.35.1 lacks.
#
# WHY THIS EXISTS
#
# as_config.h's Android block (#elif defined(ANDROID) || defined(__ANDROID__))
# handles exactly three architectures:
#
#     ARM / ARM64 ... AS_ARM / AS_ARM64
#     i386        ... AS_X86        (guarded by !defined(__LP64__))
#     mips        ... AS_MIPS
#
# There is no __x86_64__ branch, so on an x86_64 Android build none of the
# AS_* architecture macros gets defined and AngelScript silently falls back to
# AS_MAX_PORTABILITY. In that mode every native calling convention is rejected,
# so the very first registration fails:
#
#     RegisterGlobalFunction("void log(const string &in)", asFUNCTION(...),
#                            asCALL_CDECL)   ->  asNOT_SUPPORTED
#
# which trips ROR_ASSERT(result >= 0) in ScriptEngine::init() and aborts.
#
# THIS IS AN EMULATOR-ONLY DEFECT. arm64-v8a - the only shipping ABI (D-003) -
# takes the __aarch64__ branch, gets AS_ARM64, and is entirely unaffected. It
# still has to be fixed, because the emulator is the only execution vehicle
# available (D-013) and startup cannot get past scripting without it. A neat
# illustration of why emulator results are not Gate 1 evidence: this bug does
# not exist on the target, and a bug that does exist there could equally well be
# invisible here.
#
# The fix is to use the same settings Linux already uses for x86_64. Android's
# x86_64 ABI *is* System V AMD64 - the same one - so this is filling in an
# omission rather than inventing a configuration.
#
# Invoked as: cmake -DAS_SRC=<dir> -P angelscript-android-x64-patch.cmake

if(NOT DEFINED AS_SRC)
    message(FATAL_ERROR "AS_SRC must be set.")
endif()

set(_file "${AS_SRC}/angelscript/source/as_config.h")

if(NOT EXISTS "${_file}")
    message(FATAL_ERROR
        "Cannot patch AngelScript: ${_file} does not exist. Check the pinned "
        "version in android/superbuild/CMakeLists.txt.")
endif()

file(READ "${_file}" _src)

if(_src MATCHES "Trussline: Android x86_64")
    message(STATUS "AngelScript: Android x86_64 support already present.")
    return()
endif()

# Anchor on the Android block's i386 branch. Matching the comment as well as the
# #elif keeps this from latching onto the identical-looking Linux branch higher
# up in the file.
set(_needle "\t\t#elif (defined(i386) || defined(__i386) || defined(__i386__)) && !defined(__LP64__)
\t\t\t// Android Intel x86 (same config as Linux x86). Tested with Intel x86 Atom System Image.")

if(NOT _src MATCHES "Android Intel x86 \\(same config as Linux x86\\)")
    message(FATAL_ERROR
        "Cannot patch AngelScript: the Android x86 branch is not where this patch "
        "expects it. Re-read as_config.h before changing the pin.")
endif()

set(_replacement "\t\t#elif defined(__x86_64__)
\t\t\t// Trussline: Android x86_64 (same config as Linux x86_64).
\t\t\t//
\t\t\t// Upstream 2.35.1 has no such branch, so an x86_64 Android build falls
\t\t\t// through to AS_MAX_PORTABILITY and rejects every native calling
\t\t\t// convention - the first RegisterGlobalFunction fails and startup aborts.
\t\t\t// Android x86_64 uses the System V AMD64 ABI, which is exactly what the
\t\t\t// Linux x86_64 branch above configures.
\t\t\t//
\t\t\t// Emulator only. arm64-v8a takes the __aarch64__ branch and never needed
\t\t\t// this.
\t\t\t#define AS_X64_GCC
\t\t\t#undef AS_NO_THISCALL_FUNCTOR_METHOD
\t\t\t#define HAS_128_BIT_PRIMITIVES
\t\t\t#define SPLIT_OBJS_BY_MEMBER_TYPES
\t\t\t#define AS_LARGE_OBJS_PASSED_BY_REF
\t\t\t#define AS_LARGE_OBJ_MIN_SIZE 5
\t\t\t#undef STDCALL
\t\t\t#define STDCALL
${_needle}")

string(REPLACE "${_needle}" "${_replacement}" _patched "${_src}")

if(_patched STREQUAL _src)
    message(FATAL_ERROR
        "Cannot patch AngelScript: the anchor did not match exactly (whitespace is "
        "the usual cause). File: ${_file}")
endif()

file(WRITE "${_file}" "${_patched}")
message(STATUS "AngelScript: added Android x86_64 (AS_X64_GCC) configuration.")
