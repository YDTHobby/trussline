// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trussline bloom - shared full-screen vertex stage (ROADMAP 6.4).
//
// OGRE's own bloom shaders ship as GLSL/GLSLES and HLSL/Cg only, with no
// glslang variant, so they cannot compile for Vulkan. These are written in the
// project's unified form instead.
#include <OgreUnifiedShader.h>

OGRE_UNIFORMS(
    uniform mat4 worldViewProj;
)

MAIN_PARAMETERS
IN(vec4 position, POSITION)
IN(vec2 uv0, TEXCOORD0)
OUT(vec2 texcoord, TEXCOORD0)
MAIN_DECLARATION
{
    gl_Position = mul(worldViewProj, position);
    texcoord = uv0;
}
