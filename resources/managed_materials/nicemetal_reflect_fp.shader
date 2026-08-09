// Shared Cg-free environment reflection fragment stage.
#include <OgreUnifiedShader.h>

SAMPLER2D(Specular_Map, 0);
SAMPLERCUBE(cubeMap, 1);

MAIN_PARAMETERS
IN(vec2 texcoord, TEXCOORD0)
IN(vec3 viewDirection, TEXCOORD1)
IN(vec3 worldNormal, TEXCOORD2)
IN(vec4 vertexColour, COLOR)
MAIN_DECLARATION
{
    vec3 reflectionDirection = reflect(viewDirection, normalize(worldNormal));
    reflectionDirection.z = -reflectionDirection.z;

    vec4 emissiveColour = texture2D(Specular_Map, texcoord);
#ifdef NICEMETAL_VERTEX_COLOUR
    emissiveColour += vertexColour.b / 3.0 - vertexColour.a / 2.0;
#endif
    gl_FragColor = textureCube(cubeMap, reflectionDirection) * emissiveColour;
    gl_FragColor.a = 1.0;
}
