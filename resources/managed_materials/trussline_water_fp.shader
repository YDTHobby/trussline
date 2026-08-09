// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trussline water fragment stage - ROADMAP 6.3 (Hydrax/fresnel replacement).
//
// Owned, RTT-free water: analytic ripple normals, a Schlick fresnel blend
// between a deep-water colour and a sky tint derived from the scene's ambient
// (so dusk water darkens with the Trussline sky), and a tight sun glint. The
// legacy path rendered the scene 2-3 times into reflection/refraction targets
// - a bandwidth bill a tiler cannot pay (ROADMAP 6.1) - and shaded them with
// the last Cg program in the repository. This replaces both at the cost of a
// mirror image nobody at truck-sim camera angles can point to.
//
// Standalone-program caveats (same as trussline_pbr.program documents): no
// RTSS means no PSSM shadow term and no fog on this surface. Water is a poor
// shadow receiver anyway (translucent, always moving) and no shipped terrain
// combines fog with water; both are recorded rather than pretended away.
#include <OgreUnifiedShader.h>

OGRE_UNIFORMS(
    uniform vec4 lightDiffuse;
    uniform vec4 ambient;          //!< scene ambient - tracks the procedural sky's time of day
    uniform float simTime;
    uniform vec4 deepColour;
    uniform vec4 waterParams;      //!< x=ripple uv scale, y=ripple strength, z=base opacity, w=specular power
)

SAMPLER2D(Water_Map, 0);

MAIN_PARAMETERS
IN(vec3 worldPosition, TEXCOORD0)
IN(vec3 worldNormal, TEXCOORD1)
IN(vec3 worldEye, TEXCOORD2)
IN(vec4 worldLight, TEXCOORD3)
IN(vec2 texcoord, TEXCOORD4)
MAIN_DECLARATION
{
    vec3 V = normalize(worldEye - worldPosition);
    // w=0 marks a directional light, so the same expression serves both.
    vec3 L = normalize(worldLight.xyz - worldPosition * worldLight.w);

    // Four unrolled gerstner-slope terms. Directions are deliberately
    // irrational-ish so the pattern never visibly tiles; frequencies span
    // roughly 2 m to 14 m at the default uv scale.
    vec2 p = worldPosition.xz * waterParams.x;
    float t = simTime;
    vec2 slope = vec2(0.0, 0.0);
    vec2 d1 = vec2( 0.816, -0.578); slope += d1 * cos(dot(p, d1) * 0.44 + t * 0.9);
    vec2 d2 = vec2(-0.242,  0.970); slope += d2 * cos(dot(p, d2) * 0.77 + t * 1.4) * 0.65;
    vec2 d3 = vec2( 0.573,  0.820); slope += d3 * cos(dot(p, d3) * 1.62 + t * 2.2) * 0.40;
    vec2 d4 = vec2(-0.906, -0.423); slope += d4 * cos(dot(p, d4) * 2.90 + t * 3.1) * 0.25;

    // The interpolated normal carries the CPU wavefield when waves are on;
    // the analytic term rides on top of it either way.
    vec3 N = normalize(normalize(worldNormal) + vec3(slope.x, 0.0, slope.y) * waterParams.y);

    float NdotV = max(dot(N, V), 0.0);
    float fresnel = 0.02 + 0.98 * pow(1.0 - NdotV, 5.0);

    // Two scrolled samples of the classic water texture keep broadband detail
    // the sine sum cannot supply, and keep some visual continuity with the old
    // basic water. Modulation is deliberately light.
    vec3 tex = texture2D(Water_Map, texcoord * 8.0 + vec2(t * 0.013, t * 0.021)).rgb;
    vec3 tex2 = texture2D(Water_Map, texcoord * 5.0 - vec2(t * 0.017, t * 0.008)).rgb;
    vec3 detail = mix(vec3(1.0, 1.0, 1.0), (tex + tex2) * 0.5, 0.35);

    vec3 base = deepColour.rgb * detail;
    // Sky tint from scene ambient: cheap, and it follows dawn/dusk for free.
    vec3 skyTint = ambient.rgb * 1.5 + lightDiffuse.rgb * 0.15;

    vec3 colour = mix(base, skyTint, fresnel);

    // Sun glint - tight Blinn lobe, fresnel-weighted so it lives at grazing
    // angles where real glitter does.
    vec3 H = normalize(L + V);
    float spec = pow(max(dot(N, H), 0.0), waterParams.w);
    colour += lightDiffuse.rgb * spec * (0.25 + 0.75 * fresnel);

    // Looking straight down you see into the water; at grazing angles it
    // closes up. Never fully opaque - the bottom plane supplies the depth.
    float alpha = clamp(waterParams.z + (1.0 - waterParams.z) * fresnel, 0.0, 0.97);

    gl_FragColor = vec4(colour, alpha);
}
