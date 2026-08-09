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

// SkyX skydome vertex stage, ported from the original GLSL 1.x source
// (`SkyX_Skydome.vertex`) to the shared OgreUnifiedShader form so one source
// compiles for GLSLang/SPIR-V, desktop GLSL and HLSL. The scattering maths is
// unchanged; only the dialect differs - `attribute`/`varying` become IN/OUT and
// the fixed-function `gl_ModelViewProjectionMatrix` becomes an explicit uniform.
#include <OgreUnifiedShader.h>

OGRE_UNIFORMS(
    uniform mat4 uWorldViewProj;
    // Global information
    uniform vec3 uLightDir;
    // Position information
    uniform vec3 uCameraPos;
    uniform vec3 uInvWaveLength;
    uniform float uInnerRadius;
    // Scattering parameters
    uniform float uKrESun; // Kr * ESun
    uniform float uKmESun; // Km * ESun
    uniform float uKr4PI;  // Kr * 4 * PI
    uniform float uKm4PI;  // Km * 4 * PI
    // Atmosphere properties
    uniform float uScale;               // 1 / (outerRadius - innerRadius)
    uniform float uScaleDepth;          // Where the average atmosphere density is found
    uniform float uScaleOverScaleDepth; // Scale / ScaleDepth
    // Number of samples
    uniform int uNumberOfSamples;
    uniform float uSamples;
)

float skydomeScale(float fCos, float scaleDepth)
{
    float x = 1.0 - fCos;
    return scaleDepth * exp(-0.00287 + x * (0.459 + x * (3.83 + x * (-6.80 + x * 5.25))));
}

MAIN_PARAMETERS
IN(vec4 vertex, POSITION)
IN(vec3 uv0, TEXCOORD0)
IN(vec2 uv1, TEXCOORD1)
IN(float uv2, TEXCOORD2)
OUT(vec2 vUV, TEXCOORD0)
OUT(vec3 vRayleighColor, TEXCOORD1)
OUT(vec3 vMieColor, TEXCOORD2)
OUT(vec3 vDirection, TEXCOORD3)
OUT(float vOpacity, TEXCOORD4)
OUT(float vHeight, TEXCOORD5)
MAIN_DECLARATION
{
    // Clip space position
    gl_Position = mul(uWorldViewProj, vertex);

    vec3 v3Pos = uv0;
    v3Pos.y += uInnerRadius;

    vec3 v3Ray = v3Pos - uCameraPos;

    float fFar = length(v3Ray);
    v3Ray /= fFar;

    // Calculate the ray's starting position, then calculate its scattering offset
    vec3 v3Start = uCameraPos;
    float fHeight = uCameraPos.y;
    float fStartAngle = dot(v3Ray, v3Start) / fHeight;
    // NOTE: fDepth is not passed as a parameter (like a constant) to avoid the
    // little precision issue (appreciable)
    float fDepth = exp(uScaleOverScaleDepth * (uInnerRadius - uCameraPos.y));
    float fStartOffset = fDepth * skydomeScale(fStartAngle, uScaleDepth);

    // Init loop variables
    float fSampleLength = fFar / uSamples;
    float fScaledLength = fSampleLength * uScale;
    vec3 v3SampleRay = v3Ray * fSampleLength;
    vec3 v3SamplePoint = v3Start + v3SampleRay * 0.5;

    // Loop the ray
    vec3 color = vec3(0.0, 0.0, 0.0);
    for (int i = 0; i < uNumberOfSamples; i++)
    {
        float fSampleHeight = length(v3SamplePoint);
        float fSampleDepth = exp(uScaleOverScaleDepth * (uInnerRadius - fSampleHeight));

        float fLightAngle = dot(uLightDir, v3SamplePoint) / fSampleHeight;
        float fCameraAngle = dot(v3Ray, v3SamplePoint) / fSampleHeight;

        float fScatter = (fStartOffset + fSampleDepth *
            (skydomeScale(fLightAngle, uScaleDepth) - skydomeScale(fCameraAngle, uScaleDepth)));
        vec3 v3Attenuate = exp(-fScatter * (uInvWaveLength * uKr4PI + uKm4PI));

        // Accumulate color
        v3Attenuate *= (fSampleDepth * fScaledLength);
        color += v3Attenuate;

        // Next sample point
        v3SamplePoint += v3SampleRay;
    }

    // Outputs
    vRayleighColor = color * (uInvWaveLength * uKrESun);
    vMieColor      = color * uKmESun;
    vDirection     = uCameraPos - v3Pos;
    vUV            = uv1;
    vOpacity       = uv2;
    vHeight        = 1.0 - uv0.y;
}
