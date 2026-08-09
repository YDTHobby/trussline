/*
    This source file is part of Rigs of Rods
    Copyright 2005-2012 Pierre-Michel Ricordel
    Copyright 2007-2012 Thomas Fischer

    For more information, see http://www.rigsofrods.org/

    Rigs of Rods is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.

    Rigs of Rods is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with Rigs of Rods. If not, see <http://www.gnu.org/licenses/>.
*/

#pragma once

#include "ForwardDeclarations.h"

#include <Ogre.h>

namespace RoR {

/// @addtogroup Gfx
/// @{

/// A dynamic environment probe; Creates a cubemap with realtime reflections around specified point.
class GfxEnvmap
{
public:

    GfxEnvmap();
    ~GfxEnvmap();

    void SetupEnvMap();
    void UpdateEnvMap(Ogre::Vector3 center, GfxActor* gfx_actor, bool full = false);

    /// Forces the "does anything sample the cubemap?" scan to run again. Call
    /// when material state may have changed - a spawned actor or a loaded
    /// terrain can bring content that samples `EnvironmentTexture`.
    void InvalidateSampledCache() { m_sampled_dirty = true; }

private:

    /// True if any loaded material has a texture unit reading `EnvironmentTexture`.
    bool IsSampledByAnyMaterial();

    static const unsigned int NUM_FACES = 6;

    Ogre::Camera*        m_cameras[NUM_FACES];
    Ogre::RenderTarget*  m_render_targets[NUM_FACES];
    Ogre::TexturePtr     m_rtt_texture;
    int                  m_update_round; /// Render targets are updated one-by-one; this is the index of next target to update.
    int                  m_update_interval_countdown = 0; //!< Frames until the next bounded face-update batch.
    bool                 m_sampled_dirty = true;   //!< Re-run the scan on the next update.
    bool                 m_sampled_cached = true;  //!< Last scan result; assume sampled until proven otherwise.
    int                  m_sampled_recheck_countdown = 0; //!< Frames until the scan is re-run regardless.
};

/// @} // addtogroup Gfx

} // namespace RoR
