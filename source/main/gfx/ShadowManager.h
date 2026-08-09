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

/// @file
/// @author Thomas Fischer (thomas{AT}thomasfischer{DOT}biz)
/// @date   5th of July 2010

#pragma once

#include <Terrain/OgreTerrain.h>
#include <OgreShadowCameraSetupPSSM.h>
#include <Terrain/OgreTerrainMaterialGeneratorA.h>

#include "Application.h"
#include "Application.h"

// (was OgreTerrainPSSMMaterialGenerator.h - the vendored fork is gone; see the
// note in TerrainGeometryManager.cpp. OgreTerrainMaterialGeneratorA.h above
// supplies SM2Profile now.)

namespace RoR {

/// @addtogroup Gfx
/// @{

//Store datas using structs
struct PSSM_Shadows_Data
{
    Ogre::ShadowCameraSetupPtr mPSSMSetup;
    bool mDepthShadows;
    int ShadowsTextureNum;
    int Quality;
    float lambda;
};

class ShadowManager
{
public:

    ShadowManager();
    ~ShadowManager();

    void loadConfiguration();

    void updatePSSM();

    /// Logs, per cascade, how many triangles the caster pass actually drew, the
    /// view-space range the cascade covers, and the projected depth the receiver
    /// compares against. Answers "is this cascade empty?" by reading render-target
    /// counters rather than sampling the depth texture, which is what
    /// `diag_shadow_debug_overlay` does and what took the Mali driver down with
    /// VK_ERROR_DEVICE_LOST after ~3 minutes (V-132 7b).
    void logCascadeDiagnostics();

    void updateTerrainMaterial(Ogre::TerrainMaterialGeneratorA::SM2Profile* matProfile);

protected:

    void processPSSM();
    void configureRTSSPSSM(const Ogre::PSSMShadowCameraSetup::SplitPointList& splitPointList);

    /// Clears the shadow technique *and* the RTSS receiver term. Selecting "no
    /// shadows" used to set nothing at all, so shadows survived every terrain
    /// reload once enabled - see the comment on the definition.
    void disableShadows();

    int updateShadowTechnique();

    PSSM_Shadows_Data PSSM_Shadows;
};

/// @} // addtogroup Gfx

} // namespace RoR
