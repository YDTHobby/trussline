/*
    This source file is part of Rigs of Rods
    Copyright 2005-2012 Pierre-Michel Ricordel
    Copyright 2007-2012 Thomas Fischer
    Copyright 2013-2020 Petr Ohlidal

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

#include "IGfxWater.h"
#include "Application.h"

#include <OgreHardwareVertexBuffer.h> // Ogre::HardwareVertexBufferSharedPtr
#include <OgreMesh.h>
#include <OgrePlane.h>
#include <OgreVector3.h>

namespace RoR {

/// @addtogroup Gfx
/// @{

/// The one graphics-water implementation (ROADMAP 6.3). A camera-following
/// plane shaded by the owned `Trussline/Water` program - analytic ripples,
/// fresnel, sun glint - over the classic black bottom plane. The CPU wavefield
/// still displaces the plane's vertices when waves are enabled, so gameplay
/// waves stay visible. There are no reflection/refraction RTTs: rendering the
/// scene extra times is unpayable bandwidth on a tiler (6.1), and the RTT path
/// carried the last Cg program in the repository.
class GfxWater : public IGfxWater
{
public:

    GfxWater(Ogre::Vector3 terrn_size, float initial_water_height);
    ~GfxWater();

    void SetWaterBottomHeight(float value) override;
    void SetWaterVisible(bool value) override;
    void UpdateWater() override;
    void FrameStepWater(float dt) override;
    void SetForcedCameraTransform(Ogre::Radian fovy, Ogre::Vector3 pos, Ogre::Quaternion rot) override;
    void ClearForcedCameraTransform() override;

private:

    void           ShowWave(Ogre::Vector3 refpos);
    void           PrepareWater();

    bool                  m_water_visible = true;
    float                 m_visual_water_height = 0.f;
    float                 m_bottom_height = 0.f;
    float                 m_waterplane_mesh_scale = 1.f;
    Ogre::Vector3         m_map_size = Ogre::Vector3::ZERO;
    Ogre::Plane           m_water_plane;
    Ogre::MeshPtr         m_waterplane_mesh;
    Ogre::Entity*         m_waterplane_entity = nullptr;
    Ogre::SceneNode*      m_waterplane_node = nullptr;
    Ogre::HardwareVertexBufferSharedPtr  m_waterplane_vert_buf;
    float*                m_waterplane_vert_buf_local = nullptr;
    bool                  m_waterplane_force_update_pos = false;
    Ogre::SceneNode*      m_bottomplane_node = nullptr;
    Ogre::Plane           m_bottom_plane;

    // Forced camera transform: the survey-map creator renders the scene from
    // its own top-down camera and tells the water where "the camera" is so the
    // plane recenters under it.
    bool                  m_cam_forced = false;
    Ogre::Radian          m_cam_forced_fovy = Ogre::Radian(0.f);
    Ogre::Vector3         m_cam_forced_position = Ogre::Vector3::ZERO;
    Ogre::Quaternion      m_cam_forced_orientation = Ogre::Quaternion::IDENTITY;
};

/// @} // addtogroup Gfx

} // namespace RoR
