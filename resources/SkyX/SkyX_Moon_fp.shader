/*
--------------------------------------------------------------------------------
This source file is part of SkyX.
Visit http://www.paradise-studios.net/products/skyx/

Copyright (C) 2009-2012 Xavier Verguin Gonzalez <xavyiy@gmail.com>

This program is free software; you can redistribute it and/or modify it under
the terms of the GNU Lesser General Public License as published by the Free Software
Foundation; either version 2 of the License, or (at your option) any later
version.

This program is distributed in the hope that it will be useful, but WITHOUT
ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
FOR A PARTICULAR PURPOSE. See the GNU Lesser General Public License for more details.

You should have received a copy of the GNU Lesser General Public License along with
this program; if not, write to the Free Software Foundation, Inc., 59 Temple
Place - Suite 330, Boston, MA 02111-1307, USA, or go to
http://www.gnu.org/copyleft/lesser.txt.
--------------------------------------------------------------------------------
*/

// SkyX moon fragment stage, ported from `SkyX_Moon.fragment`. Phase, halo and
// horizon-fade maths is unchanged; the accumulator is a local so the source
// compiles as SPIR-V and HLSL as well as GLSL.
#include <OgreUnifiedShader.h>

OGRE_UNIFORMS(
    uniform vec3 uMoonPhase;
    uniform vec3 uMoonHalo1;
    uniform vec3 uMoonHalo2;
    uniform float uMoonHaloFlip;
)

SAMPLER2D(uMoon, 0);
SAMPLER2D(uMoonHalo, 1);

MAIN_PARAMETERS
IN(vec4 vUVYLength, TEXCOORD0)
MAIN_DECLARATION
{
    // Output color
    vec4 result = texture2D(uMoon, vUVYLength.xy);

    // Moon phase + halo
    float radius = abs(uMoonPhase.x);
    vec2 center = vec2(uMoonPhase.y, 0.5);
    float dist = length(vUVYLength.xy - center);
    float att = clamp((radius - dist + 0.015) * 40.0, 0.0, 1.0);

    float UVYLength_x = vUVYLength.x;
    if (uMoonHaloFlip > 0.5)
    {
        UVYLength_x = 1.0 - vUVYLength.x;
    }

    vec2 haloUV = vec2(UVYLength_x / 4.0, vUVYLength.y / 2.0);
    vec2 halo1UV = vec2(uMoonHalo1.x + haloUV.x, uMoonHalo1.y + haloUV.y);
    vec2 halo2UV = vec2(uMoonHalo2.x + haloUV.x, uMoonHalo2.y + haloUV.y);

    float haloIntensity = texture2D(uMoonHalo, halo1UV).w * uMoonHalo1.z +
                          texture2D(uMoonHalo, halo2UV).w * uMoonHalo2.z;

    haloIntensity = pow(haloIntensity, uMoonPhase.z);

    if (uMoonPhase.x > 0.0)
    {
        result.rgb *= 0.16 + (1.0 - 0.16) * (1.0 - att);
        result.rgb += clamp(haloIntensity - result.r, 0.0, 1.0) * (1.0 - (1.0 - att) * result.a);
    }
    else
    {
        result.rgb *= 0.16 + (1.0 - 0.16) * att;
        result.rgb += clamp(haloIntensity - result.r, 0.0, 1.0) * (1.0 - att * result.a);
    }

    // Anti-alias at moon edges hack
    result.rgb += (1.0 - result.a) * 1.4 * (1.0 - pow(result.a, 2.0 * haloIntensity));
    result.rgb = clamp(result.rgb, 0.0, 1.0);

    result.a = max(result.a, haloIntensity);

    // Transparency at horizon
    result.w *= clamp((vUVYLength.z / vUVYLength.w) * 10.0, 0.0, 1.0);

    gl_FragColor = result;
}
