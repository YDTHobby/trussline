// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trussline procedural sky - vertex stage.
//
// Replaces Caelum (LGPLv3 + eight Cg shaders) with an owned, analytic sky. The
// dome is drawn as background geometry with depth writes off, so it costs one
// cheap full-screen-ish pass and adds no render target - which is what the
// Phase 6.1 TBDR rules ask for. All colour is computed from the view direction
// in the fragment stage; this stage only forwards that direction.
#include <OgreUnifiedShader.h>

OGRE_UNIFORMS(
    uniform mat4 worldviewproj;
)

MAIN_PARAMETERS
IN(vec4 position, POSITION)
OUT(vec3 skyDirection, TEXCOORD0)
MAIN_DECLARATION
{
    // The dome is authored around the origin and follows the camera, so object
    // space *is* the view direction. Normalising happens per-fragment so the
    // gradient stays smooth across the large triangles of a low-poly dome.
    skyDirection = position.xyz;

    vec4 clip = mul(worldviewproj, position);
    // Force the dome onto the far plane so it never occludes real geometry and
    // never needs a depth write of its own.
    gl_Position = vec4(clip.x, clip.y, clip.w, clip.w);
}
