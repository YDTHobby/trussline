// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trussline procedural sky - fragment stage.
//
// Everything here is analytic: no lookup textures, no noise image, no render
// target. That keeps the sky's bandwidth cost near zero on a tiler and means
// the whole thing ships as two shader files rather than a vendored library.
//
// Colour model, in order of contribution:
//   1. A zenith-to-horizon gradient whose endpoints are supplied per-frame,
//      already tinted for the current time of day by the C++ side.
//   2. A warm scattering lobe around the sun, widening as the sun nears the
//      horizon - this is what sells sunrise/sunset.
//   3. The sun disc itself, with a soft edge.
//   4. An optional cloud band from cheap value noise, fading out at the
//      horizon so the dome never shows a hard cloud/ground seam.
#include <OgreUnifiedShader.h>

// The same ACES curve and grade every other surface gets. The sky is the one
// thing `TonemapSRS` cannot reach - it runs its own program rather than an RTSS
// render state - so without this the frame carries two different transfers. In
// practice the sky is a smooth gradient and the seam against the terrain is not
// visible, which is why this survived as the last open half of ROADMAP 6.4; but
// "not visible" is not "consistent", and the grade drifts apart as soon as the
// exposure CVar moves off its default.
//
// Note there is no `USE_LINEAR_COLOURS` here on purpose: this shader composes
// display-referred colours supplied by `SkyManager` and writes straight to the
// framebuffer with no `FFPColour` transfer after it, so `TL_Tonemap` takes its
// non-linear branch - linearise, map, re-encode - which is the correct one.
#include <TrusslineLib_Tonemap.glsl>

OGRE_UNIFORMS(
    uniform vec4 skyZenithColour;    //!< rgb; a unused
    uniform vec4 skyHorizonColour;   //!< rgb; a unused
    uniform vec4 sunDirection;       //!< xyz normalised, w unused
    uniform vec4 sunColour;          //!< rgb; a = disc intensity
    uniform vec4 skyParams;          //!< x=cloud cover 0..1, y=cloud sharpness, z=time, w=haze
    uniform vec4 tl_tonemap_params;  //!< x=exposure, y=grade, z=saturation, w=enabled
)

// --- cheap value noise -----------------------------------------------------
// Two octaves is enough for a soft cloud band at sky scale, and costs far less
// than sampling a noise texture (which would also be another asset to license).
float skyHash(vec2 p)
{
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float skyValueNoise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (vec2(3.0, 3.0) - 2.0 * f); // smoothstep weights

    float a = skyHash(i);
    float b = skyHash(i + vec2(1.0, 0.0));
    float c = skyHash(i + vec2(0.0, 1.0));
    float d = skyHash(i + vec2(1.0, 1.0));

    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

MAIN_PARAMETERS
IN(vec3 skyDirection, TEXCOORD0)
MAIN_DECLARATION
{
    vec3 dir = normalize(skyDirection);
    float height = clamp(dir.y, 0.0, 1.0);

    // 1. Base gradient. The pow curve keeps the horizon band tight rather than
    //    smearing half the dome into the horizon colour.
    float gradient = pow(1.0 - height, 2.5);
    vec3 colour = mix(skyZenithColour.rgb, skyHorizonColour.rgb, gradient);

    // 2. Scattering lobe around the sun. The exponent shrinks as the sun drops,
    //    which widens the glow exactly when a real sunset would.
    float sunCos = clamp(dot(dir, sunDirection.xyz), 0.0, 1.0);
    float sunHeight = clamp(sunDirection.y, 0.0, 1.0);
    float lobeExponent = mix(8.0, 64.0, sunHeight);
    float lobe = pow(sunCos, lobeExponent);
    colour += sunColour.rgb * lobe * mix(0.9, 0.35, sunHeight);

    // Horizon haze - brightens the band the sun is actually behind.
    float haze = pow(1.0 - height, 6.0) * pow(sunCos, 2.0) * skyParams.w;
    colour += sunColour.rgb * haze;

    // 3. Sun disc. Smoothstep rather than a hard cutoff so it stays clean
    //    without any multisampling.
    float disc = smoothstep(0.9995, 0.9999, sunCos);
    colour += sunColour.rgb * disc * sunColour.a;

    // 4. Cloud band. Projected onto the dome by dividing by height, which gives
    //    the usual flat-layer perspective for free. Skipped entirely when cover
    //    is zero so the cheapest preset really is cheaper.
    float cover = skyParams.x;
    if (cover > 0.001 && dir.y > 0.02)
    {
        vec2 cloudUv = (dir.xz / max(dir.y, 0.08)) * 0.35;
        cloudUv += vec2(skyParams.z * 0.01, skyParams.z * 0.004); // slow drift

        float n = skyValueNoise(cloudUv) * 0.65 + skyValueNoise(cloudUv * 2.7) * 0.35;

        // Remap so `cover` behaves like a coverage fraction rather than a bias.
        float density = smoothstep(1.0 - cover, 1.0 - cover * 0.35, n);
        density *= smoothstep(0.02, 0.35, dir.y);   // fade out at the horizon
        density = pow(density, max(skyParams.y, 0.1));

        // Lit from the sun side, ambient from the zenith colour.
        vec3 cloudLit = mix(skyZenithColour.rgb * 1.15, sunColour.rgb, lobe * 0.5 + 0.25);
        vec3 cloudShadow = skyHorizonColour.rgb * 0.55;
        vec3 cloudColour = mix(cloudShadow, cloudLit, clamp(sunHeight + 0.35, 0.0, 1.0));

        colour = mix(colour, cloudColour, clamp(density, 0.0, 1.0));
    }

    vec4 result = vec4(colour, 1.0);

    // `w` carries the on/off switch rather than a second uniform, so the CVar
    // toggle costs nothing but a branch that is uniform across the draw.
    if (tl_tonemap_params.w > 0.5)
    {
        TL_Tonemap(tl_tonemap_params, result);
    }

    gl_FragColor = result;
}
