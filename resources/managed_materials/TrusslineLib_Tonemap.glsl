// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trussline tonemapping and colour grading - ROADMAP 6.4.
//
// This runs *inside* each material's fragment shader, not as a full-screen
// post pass, and that is the whole point. A conventional bloom/tonemap chain
// renders the scene to an offscreen target and blits it back, and that extra
// bandwidth pass is exactly what ROADMAP 6.1's TBDR rules forbid on a tiler -
// it is the same reasoning that deferred dynamic resolution scaling (V-129).
// Applied per-fragment in the existing pass, tonemapping costs a handful of
// ALU ops and reads no extra memory at all.
//
// Injected by TrusslineTonemapSRS at fragment stage 450: after fog (400), which
// is part of the scene radiance and must be tonemapped with it, and before
// FFPColour's sRGB `COLOUR_TRANSFER` at stage 500.

// ACES filmic approximation (Narkowicz 2015). Cheap enough for a mobile
// fragment shader and far better behaved in highlights than a Reinhard curve:
// bright sunlit metal rolls off instead of clipping to flat white.
vec3 TL_ACESFilm(vec3 x)
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

// params: x = exposure, y = grade strength, z = saturation, w = unused.
void TL_Tonemap(in vec4 params, inout vec4 colour)
{
    // The lighting stages disagree about colour space: Cook-Torrance sets
    // USE_LINEAR_COLOURS and works in linear, the fixed-function path does not.
    // Tonemapping a gamma-encoded value produces a washed, milky image, so
    // linearise when we are not already linear and undo it afterwards. Both
    // branches leave `colour` in whatever space the caller handed us, so
    // FFPColour's transfer stays correct either way.
#ifdef USE_LINEAR_COLOURS
    vec3 linearColour = colour.rgb;
#else
    vec3 linearColour = pow(colour.rgb, vec3_splat(2.2));
#endif

    linearColour *= params.x;

    // Note on what to expect: surfaces do NOT shift uniformly, and that is the
    // curve doing its job rather than a defect. Measured at exposure 0.70, the
    // terrain (mid-grey, high on the curve) stays neutral - 125.7 -> 124.8 mean,
    // with local contrast actually rising, stdev 14.91 -> 18.10 - while the
    // darker vehicle body sits lower on the S-curve where ACES compresses
    // harder and drops ~14 luma. A single exposure cannot hold both neutral,
    // because increasing contrast is precisely the point of an S-curve. Do not
    // "fix" that by scaling one path; it is not a path difference. (A per-path
    // 1.45x factor was tried on the theory that Cook-Torrance's linear output
    // needed it, and measurably changed nothing - the vehicle does not take the
    // linear branch.)

    vec3 mapped = TL_ACESFilm(linearColour);

    // Mild grading: a touch of saturation, and a slight lift of the blue end in
    // shadows so overcast scenes stop reading as flat grey. Deliberately
    // restrained - this is a truck sim in daylight, not a colour-timed film.
    float luma = dot(mapped, vec3(0.2126, 0.7152, 0.0722));
    vec3 saturated = mix(vec3_splat(luma), mapped, params.z);
    vec3 graded = saturated + vec3(-0.008, 0.0, 0.012) * (1.0 - luma) * params.y;

    mapped = clamp(mix(mapped, graded, params.y), 0.0, 1.0);

#ifdef USE_LINEAR_COLOURS
    colour.rgb = mapped;
#else
    colour.rgb = pow(mapped, vec3_splat(1.0 / 2.2));
#endif
}
