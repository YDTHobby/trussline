// Shared Cg-free vertex stage for the managed nicemetal base pass.
// OgreUnifiedShader.h maps this source to GLSLang/SPIR-V, GLSL and HLSL.
#include <OgreUnifiedShader.h>

OGRE_UNIFORMS(
    uniform mat4 worldviewproj;
    uniform vec4 lightPosition;
    uniform vec4 eyePosition;
)

MAIN_PARAMETERS
IN(vec4 position, POSITION)
IN(vec3 normal, NORMAL)
IN(vec4 colour, COLOR)
IN(vec2 uv0, TEXCOORD0)
OUT(vec4 objectPosition, TEXCOORD0)
OUT(vec3 objectNormal, TEXCOORD1)
OUT(vec4 objectLightPosition, TEXCOORD2)
OUT(vec3 objectEyePosition, TEXCOORD3)
OUT(vec2 texcoord, TEXCOORD4)
OUT(vec4 vertexColour, COLOR)
MAIN_DECLARATION
{
    gl_Position = mul(worldviewproj, position);
    objectPosition = position;
    objectNormal = normal;
    objectLightPosition = lightPosition;
    objectEyePosition = eyePosition.xyz;
    texcoord = uv0;
    vertexColour = colour;
}
