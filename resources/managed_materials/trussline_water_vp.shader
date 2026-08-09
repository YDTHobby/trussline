// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trussline water vertex stage - ROADMAP 6.3 (Hydrax/fresnel replacement).
//
// One source set for GLSLang/SPIR-V, desktop GLSL and HLSL, matching the
// nicemetal/PBR convention. The mesh is the classic CPU-waved water plane
// (GfxWater), so big waves arrive through POSITION/NORMAL updates and the
// fragment stage only adds small ripples on top - no vertex animation here,
// which keeps the buffer path and the shader path from fighting each other.
#include <OgreUnifiedShader.h>

OGRE_UNIFORMS(
    uniform mat4 worldviewproj;
    uniform mat4 world;
    uniform vec4 eyePosition;      //!< world space
    uniform vec4 lightPosition;    //!< world space; w=0 for a directional light
)

MAIN_PARAMETERS
IN(vec4 position, POSITION)
IN(vec3 normal, NORMAL)
IN(vec2 uv0, TEXCOORD0)
OUT(vec3 worldPosition, TEXCOORD0)
OUT(vec3 worldNormal, TEXCOORD1)
OUT(vec3 worldEye, TEXCOORD2)
OUT(vec4 worldLight, TEXCOORD3)
OUT(vec2 texcoord, TEXCOORD4)
MAIN_DECLARATION
{
    gl_Position = mul(worldviewproj, position);

    vec4 wp = mul(world, position);
    worldPosition = wp.xyz;
    // The plane node never scales, so no inverse-transpose is needed.
    worldNormal = mul(world, vec4(normal, 0.0)).xyz;
    worldEye = eyePosition.xyz;
    worldLight = lightPosition;
    texcoord = uv0;
}
