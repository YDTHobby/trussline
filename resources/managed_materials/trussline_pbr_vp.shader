// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trussline PBR (metallic/roughness) vertex stage - ROADMAP 6.2.
//
// One source set for GLSLang/SPIR-V, desktop GLSL and HLSL, matching the
// nicemetal convention. Everything the fragment stage needs is passed in world
// space so the lighting maths stays readable and matches the usual PBR
// references, rather than the object-space form the legacy materials use.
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
IN(vec4 colour, COLOR)
IN(vec2 uv0, TEXCOORD0)
OUT(vec3 worldPosition, TEXCOORD0)
OUT(vec3 worldNormal, TEXCOORD1)
OUT(vec3 worldEye, TEXCOORD2)
OUT(vec4 worldLight, TEXCOORD3)
OUT(vec2 texcoord, TEXCOORD4)
OUT(vec4 vertexColour, COLOR)
MAIN_DECLARATION
{
    gl_Position = mul(worldviewproj, position);

    vec4 wp = mul(world, position);
    worldPosition = wp.xyz;
    // Uniform scale is assumed, as it is for every base-content vehicle mesh;
    // a full inverse-transpose would cost more than it buys here.
    worldNormal = mul(world, vec4(normal, 0.0)).xyz;
    worldEye = eyePosition.xyz;
    worldLight = lightPosition;
    texcoord = uv0;
    vertexColour = colour;
}
