// Shared Cg-free vertex stage for the additive environment reflection pass.
#include <OgreUnifiedShader.h>

OGRE_UNIFORMS(
    uniform vec4 camPosition;
    uniform mat4 world;
    uniform mat4 worldViewProj;
)

MAIN_PARAMETERS
IN(vec4 position, POSITION)
IN(vec3 normal, NORMAL)
IN(vec4 colour, COLOR)
IN(vec2 uv0, TEXCOORD0)
OUT(vec2 texcoord, TEXCOORD0)
OUT(vec3 viewDirection, TEXCOORD1)
OUT(vec3 worldNormal, TEXCOORD2)
OUT(vec4 vertexColour, COLOR)
MAIN_DECLARATION
{
    gl_Position = mul(worldViewProj, position);
    texcoord = uv0;
    worldNormal = mul(world, vec4(normal, 0.0)).xyz;
    viewDirection = mul(world, vec4(position.xyz - camPosition.xyz, 0.0)).xyz;
    vertexColour = colour;
}
