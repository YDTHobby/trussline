// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trussline PBR (metallic/roughness) fragment stage - ROADMAP 6.2.
//
// Cook-Torrance specular with GGX distribution, Smith-Schlick visibility and
// Schlick Fresnel, plus a Lambert diffuse. Deliberately single-light: the
// terrain pass is capped at one light (V-123) and adding more shader lights
// measured 31% slower in V-100, so the budget is spent on shading quality for
// the sun rather than on a second source.
//
// Ambient specular comes from the existing baked cubemap (`gfx_envmap_enabled`)
// when PBR_ENVMAP is defined, which is what ROADMAP 6.2 means by "probe-based
// reflections" - no SSR, which is bandwidth-hostile on a tiler.
#include <OgreUnifiedShader.h>

OGRE_UNIFORMS(
    uniform vec4 lightDiffuse;
    uniform vec4 ambient;
    uniform vec4 pbrParams;   //!< x=metallic, y=roughness, z=ambient occlusion, w=unused
)

SAMPLER2D(Albedo_Map, 0);
#ifdef PBR_METALROUGH_MAP
// Convention: g = roughness, b = metallic. Matches glTF, so authoring tools
// need no special handling.
SAMPLER2D(MetalRough_Map, 1);
#endif
#ifdef PBR_ENVMAP
SAMPLERCUBE(Env_Map, 2);
#endif

MAIN_PARAMETERS
IN(vec3 worldPosition, TEXCOORD0)
IN(vec3 worldNormal, TEXCOORD1)
IN(vec3 worldEye, TEXCOORD2)
IN(vec4 worldLight, TEXCOORD3)
IN(vec2 texcoord, TEXCOORD4)
IN(vec4 vertexColour, COLOR)
MAIN_DECLARATION
{
    vec3 N = normalize(worldNormal);
    vec3 V = normalize(worldEye - worldPosition);
    // w=0 marks a directional light, so the same expression serves both.
    vec3 L = normalize(worldLight.xyz - worldPosition * worldLight.w);
    vec3 H = normalize(L + V);

    float NdotL = max(dot(N, L), 0.0);
    float NdotV = max(dot(N, V), 0.0001);
    float NdotH = max(dot(N, H), 0.0);
    float VdotH = max(dot(V, H), 0.0);

    vec4 albedoSample = texture2D(Albedo_Map, texcoord);
    vec3 albedo = albedoSample.rgb * vertexColour.rgb;

    float metallic = pbrParams.x;
    float roughness = pbrParams.y;
#ifdef PBR_METALROUGH_MAP
    vec4 mr = texture2D(MetalRough_Map, texcoord);
    roughness *= mr.g;
    metallic *= mr.b;
#endif
    // A perfectly smooth surface makes the GGX denominator explode; clamp low.
    roughness = clamp(roughness, 0.045, 1.0);
    metallic = clamp(metallic, 0.0, 1.0);

    // Dielectrics reflect ~4%; metals take their tint from the albedo.
    vec3 F0 = mix(vec3(0.04, 0.04, 0.04), albedo, metallic);

    float a = roughness * roughness;
    float a2 = a * a;

    // GGX / Trowbridge-Reitz normal distribution
    float denom = (NdotH * NdotH) * (a2 - 1.0) + 1.0;
    float D = a2 / max(3.14159265 * denom * denom, 1e-5);

    // Smith visibility, Schlick approximation with the k for direct lighting
    float k = (roughness + 1.0) * (roughness + 1.0) / 8.0;
    float Gv = NdotV / (NdotV * (1.0 - k) + k);
    float Gl = NdotL / (NdotL * (1.0 - k) + k);
    float G = Gv * Gl;

    // Schlick Fresnel
    vec3 F = F0 + (vec3(1.0, 1.0, 1.0) - F0) * pow(1.0 - VdotH, 5.0);

    vec3 specular = (D * G) * F / max(4.0 * NdotV * NdotL, 1e-4);

    // Energy conservation: what is reflected is not refracted, and metals have
    // no diffuse lobe at all.
    vec3 kD = (vec3(1.0, 1.0, 1.0) - F) * (1.0 - metallic);
    vec3 diffuse = kD * albedo / 3.14159265;

    vec3 colour = (diffuse + specular) * lightDiffuse.rgb * NdotL;

    // Ambient. The occlusion term is a flat parameter rather than a map: none
    // of the base content ships AO, and inventing one per material would be
    // worse than admitting it is constant.
    float ao = pbrParams.z;
    vec3 ambientColour = ambient.rgb * albedo * ao;

#ifdef PBR_ENVMAP
    // Probe specular. Roughness selects a mip, which is the cheap stand-in for
    // a prefiltered radiance chain - the existing cubemap is not prefiltered,
    // so this approximates rather than matches a full IBL.
    vec3 R = reflect(-V, N);
    float lod = roughness * 6.0;
    vec3 probe = textureCubeLod(Env_Map, R, lod).rgb;
    float fresnelAmbient = F0.g + (1.0 - F0.g) * pow(1.0 - NdotV, 5.0);
    ambientColour += probe * mix(vec3(fresnelAmbient, fresnelAmbient, fresnelAmbient), F0, metallic) * ao;
#endif

    colour += ambientColour;

    gl_FragColor = vec4(colour, albedoSample.a * vertexColour.a);
}
