// Shared Cg-free base fragment stage. Program declarations select the flex,
// damage and transparency variants with preprocessor definitions.
#include <OgreUnifiedShader.h>

OGRE_UNIFORMS(
    uniform vec4 lightDiffuse;
    uniform vec4 lightSpecular;
    uniform vec4 ambient;
    uniform float exponent;
)

SAMPLER2D(Diffuse_Map, 0);
SAMPLER2D(Specular_Map, 1);
#ifdef NICEMETAL_DAMAGE
SAMPLER2D(Dmg_Diffuse_Map, 2);
#endif

MAIN_PARAMETERS
IN(vec4 objectPosition, TEXCOORD0)
IN(vec3 objectNormal, TEXCOORD1)
IN(vec4 objectLightPosition, TEXCOORD2)
IN(vec3 objectEyePosition, TEXCOORD3)
IN(vec2 texcoord, TEXCOORD4)
IN(vec4 vertexColour, COLOR)
MAIN_DECLARATION
{
    vec3 normal = normalize(objectNormal);
    vec3 eyeDirection = normalize(objectEyePosition - objectPosition.xyz);
    vec3 lightDirection = normalize(
        objectLightPosition.xyz - objectPosition.xyz * objectLightPosition.w);
    vec3 halfAngle = normalize(lightDirection + eyeDirection);

    float ndotl = dot(lightDirection, normal);
    float ndoth = dot(halfAngle, normal);
    float diffuseTerm = max(ndotl, 0.0);
    float specularTerm = ndotl > 0.0 ? pow(max(ndoth, 0.0), exponent) : 0.0;

    vec4 diffuseSample = texture2D(Diffuse_Map, texcoord);
    vec4 textureColour = diffuseSample;
    vec4 specularColour = texture2D(Specular_Map, texcoord);

#ifdef NICEMETAL_DAMAGE
    textureColour = mix(textureColour, texture2D(Dmg_Diffuse_Map, texcoord), vertexColour.a);
#endif

#ifdef NICEMETAL_FLEX
    textureColour *= 1.0 - vertexColour.b / 3.0;
    specularColour += vertexColour.b / 3.0 - vertexColour.a / 2.0;
#endif

    vec4 litDiffuse = lightDiffuse * textureColour * diffuseTerm + textureColour * ambient;
    vec4 litSpecular = lightSpecular * specularTerm;
    gl_FragColor = mix(litDiffuse, litSpecular, specularColour);
#ifdef NICEMETAL_TRANSPARENT
    gl_FragColor.a = diffuseSample.a;
#else
    gl_FragColor.a = 1.0;
#endif
}
