// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trussline bloom - fragment stages (ROADMAP 6.4).
//
// Three stages selected by preprocessor define, so one source file covers the
// whole chain: BLOOM_BRIGHT (threshold + downsample), BLOOM_BLUR (separable
// gaussian, direction from a uniform so H and V share code) and BLOOM_COMPOSITE
// (additive recombine).
//
// This exists to be *measured*, not assumed. ROADMAP 6.1 rules out large
// bandwidth passes on a tiler, and unlike front-to-back sorting - a pure
// reorganisation costing no new passes - bloom adds a full-resolution offscreen
// target plus quad passes by construction. Whether that is affordable on the
// reference device is a question with a number attached, and `gfx_bloom` exists
// so the number can be taken.
#include <OgreUnifiedShader.h>

SAMPLER2D(tex0, 0);
#ifdef BLOOM_COMPOSITE
SAMPLER2D(tex1, 1);
#endif

OGRE_UNIFORMS(
    uniform vec4 bloomParams;   //!< x=threshold, y=intensity, z=texel step, w=direction (0=H,1=V)
)

MAIN_PARAMETERS
IN(vec2 texcoord, TEXCOORD0)
MAIN_DECLARATION
{
#if defined(BLOOM_BRIGHT)
    // Threshold. Anything below it contributes nothing, so ordinary lit
    // surfaces do not smear - only genuine highlights bloom.
    vec3 c = texture2D(tex0, texcoord).rgb;
    float luma = dot(c, vec3(0.2126, 0.7152, 0.0722));
    float keep = max(luma - bloomParams.x, 0.0) / max(luma, 1e-4);
    gl_FragColor = vec4(c * keep, 1.0);

#elif defined(BLOOM_BLUR)
    // Nine-tap gaussian along one axis; run twice with w flipped. Separable, so
    // the cost is 2N taps rather than N*N.
    vec2 dir = mix(vec2(1.0, 0.0), vec2(0.0, 1.0), bloomParams.w) * bloomParams.z;
    vec3 sum = texture2D(tex0, texcoord).rgb * 0.227027;
    sum += texture2D(tex0, texcoord + dir * 1.0).rgb * 0.194594;
    sum += texture2D(tex0, texcoord - dir * 1.0).rgb * 0.194594;
    sum += texture2D(tex0, texcoord + dir * 2.0).rgb * 0.121621;
    sum += texture2D(tex0, texcoord - dir * 2.0).rgb * 0.121621;
    sum += texture2D(tex0, texcoord + dir * 3.0).rgb * 0.054054;
    sum += texture2D(tex0, texcoord - dir * 3.0).rgb * 0.054054;
    sum += texture2D(tex0, texcoord + dir * 4.0).rgb * 0.016216;
    sum += texture2D(tex0, texcoord - dir * 4.0).rgb * 0.016216;
    gl_FragColor = vec4(sum, 1.0);

#else // BLOOM_COMPOSITE
    vec3 scene = texture2D(tex0, texcoord).rgb;
    vec3 bloom = texture2D(tex1, texcoord).rgb;
    gl_FragColor = vec4(scene + bloom * bloomParams.y, 1.0);
#endif
}
