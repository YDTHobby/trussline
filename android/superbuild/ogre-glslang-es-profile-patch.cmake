# Compile fragment shaders as GLSL ES so `mediump` survives into the SPIR-V.
#
# The reference GPU (Mali-G52, Bifrost) executes FP16 at twice the FP32 rate,
# and V-165 measured 15.49 ms of LOW's 34.64 ms frame as pixel-proportional -
# so half the frame is fragment work running at half the arithmetic rate it
# could. Nothing in the shipped shaders asks for FP16, and adding `mediump` to
# them would change nothing, which is the part worth explaining:
#
#   OGRE's glslang plugin replaces the version directive with `#version 460`
#   and parses with `shader.parse(&DefaultTBuiltInResource, 460, ...)`. 460 is
#   *desktop* GLSL, where precision qualifiers are accepted for source
#   compatibility and then ignored - glslang emits no `RelaxedPrecision`
#   decorations at all. The driver therefore never learns that a value may be
#   computed at half precision, and every fragment runs FP32 no matter what the
#   shader source says. The profile is the gate, not the qualifiers.
#
# This patch switches *fragment* stages to `#version 320 es` under the ES
# profile when the environment variable `TRUSSLINE_GLSLANG_ES` is set, and
# injects a default `mediump` precision. glslang then decorates relaxed values
# and the Mali compiler is free to pick FP16.
#
# Deliberately limited, because the risks are not symmetric:
#
#   - **Fragment only.** `mediump` positions produce visible vertex jitter, and
#     a wobbling world is a far worse defect than a slow one. Vertex, geometry
#     and compute stages keep the stock desktop path.
#   - **Opt-in via environment.** The app sets it from a CVar before
#     `Ogre::Root` starts, so the interleaved A/B harness can measure both sides
#     from one build, and shipping configs leave it off until the number
#     justifies it.
#   - **No per-shader fallback, on purpose.** glslang's `TShader` cannot be
#     re-parsed after a failed parse, and restructuring the compile path to
#     build a second one would make this patch far more fragile against the
#     version pin. A shader that will not compile as ES 320 therefore fails
#     loudly in the log rather than silently downgrading - which is the correct
#     behaviour for a spike whose entire purpose is to find out whether the
#     content *can* run under the ES profile.
#
# Reversing it is setting the environment variable back to unset; the stock
# path is untouched byte-for-byte when it is.

if(NOT DEFINED OGRE_SRC)
    message(FATAL_ERROR "OGRE_SRC must point at the pinned OGRE source tree.")
endif()

set(_source "${OGRE_SRC}/PlugIns/GLSLang/src/OgreGLSLang.cpp")

if(NOT EXISTS "${_source}")
    message(FATAL_ERROR
        "Cannot patch the GLSLang profile: ${_source} does not exist. "
        "Check the OGRE version pin before updating this patch.")
endif()

file(READ "${_source}" _source_src)

if(_source_src MATCHES "Trussline: GLSL ES profile")
    message(STATUS "OGRE: GLSLang ES-profile patch already present.")
    return()
endif()

# --- 1/2: choose the version directive per stage.

set(_ver_needle [=[    size_t versionPos = mSource.find("OGRE_NATIVE_GLSL_VERSION_DIRECTIVE");
    if(versionPos != String::npos)
    {
        mSource.replace(versionPos, 34, "#version 460\n");
    }]=])

set(_ver_replacement [=[    // Trussline: GLSL ES profile for fragment stages. Desktop GLSL 460 accepts
    // `mediump` and then ignores it - no RelaxedPrecision reaches the SPIR-V -
    // so the ES profile is the only way to let a Mali-class GPU use its
    // double-rate FP16 path. Vertex stages stay on 460: half-precision
    // positions jitter.
    const bool tl_es_profile = (::getenv("TRUSSLINE_GLSLANG_ES") != NULL)
                            && (mType == GPT_FRAGMENT_PROGRAM)
                            && (mSyntaxCode == "spirv");

    size_t versionPos = mSource.find("OGRE_NATIVE_GLSL_VERSION_DIRECTIVE");
    if(versionPos != String::npos)
    {
        mSource.replace(versionPos, 34, tl_es_profile
            ? "#version 320 es\nprecision mediump float;\nprecision mediump int;\n"
            : "#version 460\n");
    }]=])

string(FIND "${_source_src}" "${_ver_needle}" _ver_at)
if(_ver_at EQUAL -1)
    message(FATAL_ERROR
        "Cannot patch the GLSLang profile: the version-directive block in "
        "${_source} does not match the pinned OGRE version.")
endif()

string(REPLACE "${_ver_needle}" "${_ver_replacement}" _source_src "${_source_src}")

# --- 2/2: parse under the matching profile.

set(_parse_needle [=[    // minimal version is 430 for explicit uniform location, but we use latest to get all features
    if (!shader.parse(&DefaultTBuiltInResource, 460, false, EShMsgSpvRules))]=])

set(_parse_replacement [=[    // minimal version is 430 for explicit uniform location, but we use latest to get all features
    // Trussline: the ES profile is what makes glslang honour `mediump` and emit
    // RelaxedPrecision. `forwardCompatible` is false so the ES-removed builtins
    // the unified-shader header still relies on keep resolving.
    bool tl_parse_ok;
    if (tl_es_profile)
    {
        LogManager::getSingleton().logMessage(
            "Trussline: compiling " + mName + " as GLSL ES 320 (mediump default)");
        tl_parse_ok = shader.parse(&DefaultTBuiltInResource, 320, EEsProfile, false, false,
                                   EShMsgSpvRules);
    }
    else
    {
        tl_parse_ok = shader.parse(&DefaultTBuiltInResource, 460, false, EShMsgSpvRules);
    }
    if (!tl_parse_ok)]=])

string(FIND "${_source_src}" "${_parse_needle}" _parse_at)
if(_parse_at EQUAL -1)
    message(FATAL_ERROR
        "Cannot patch the GLSLang profile: the parse call in ${_source} does "
        "not match the pinned OGRE version.")
endif()

string(REPLACE "${_parse_needle}" "${_parse_replacement}" _source_src "${_source_src}")

file(WRITE "${_source}" "${_source_src}")
message(STATUS "OGRE: GLSLang ES-profile patch applied to ${_source}.")
