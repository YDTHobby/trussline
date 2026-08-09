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

// SkyX skydome fragment stage, ported from `SkyX_Skydome.fragment`. The phase
// function and night/starfield terms are unchanged; `gl_FragColor` becomes an
// explicit output so the source also compiles as SPIR-V and HLSL. LDR and
// STARFIELD remain preprocessor variants selected by the program declarations.
#include <OgreUnifiedShader.h>

OGRE_UNIFORMS(
    uniform float uTime;
    uniform vec3 uLightDir;
    // Phase function
    uniform float uG;
    uniform float uG2;
    // Exposure
    uniform float uExposure;
)

#ifdef STARFIELD
SAMPLER2D(uStarfield, 0);
#endif

MAIN_PARAMETERS
IN(vec2 vUV, TEXCOORD0)
IN(vec3 vRayleighColor, TEXCOORD1)
IN(vec3 vMieColor, TEXCOORD2)
IN(vec3 vDirection, TEXCOORD3)
IN(float vOpacity, TEXCOORD4)
IN(float vHeight, TEXCOORD5)
MAIN_DECLARATION
{
    float fCos = dot(uLightDir, vDirection) / length(vDirection);
    float fCos2 = fCos * fCos;

    float rayleighPhase = 0.75 * (1.0 + 0.5 * fCos2);

    float miePhase = 1.5 * ((1.0 - uG2) / (2.0 + uG2)) *
                     (1.0 + fCos2) / pow(1.0 + uG2 - 2.0 * uG * fCos, 1.5);

    vec4 result;
#ifdef LDR
    result = vec4((1.0 - exp(-uExposure * (rayleighPhase * vRayleighColor + miePhase * vMieColor))), vOpacity);
#else // HDR
    result = vec4(uExposure * (rayleighPhase * vRayleighColor + miePhase * vMieColor), vOpacity);
#endif // LDR

    // For night rendering
    float nightmult = clamp(1.0 - max(result.x, max(result.y, result.z)) * 10.0, 0.0, 1.0);

    vec3 nightTint = vec3(0.05, 0.05, 0.1) *
        (2.0 - 0.75 * clamp(-uLightDir.y, 0.0, 1.0)) * pow(vHeight, 3.0);

#ifdef STARFIELD
    vec3 stars = texture2D(uStarfield, vUV + uTime).xyz *
        (0.35 + clamp(-uLightDir.y * 0.45, 0.0, 1.0));
    #ifdef LDR
        result.xyz += nightmult * (nightTint + stars);
    #else // HDR (Linear pipeline -> Gamma correction)
        result.xyz += nightmult * (pow(nightTint, vec3(2.2, 2.2, 2.2)) + stars);
    #endif // LDR
#else // NO STARFIELD
    #ifdef LDR
        result.xyz += nightmult * nightTint;
    #else // HDR (Linear pipeline -> Gamma correction)
        result.xyz += nightmult * pow(nightTint, vec3(2.2, 2.2, 2.2));
    #endif // LDR
#endif // STARFIELD

    gl_FragColor = result;
}
