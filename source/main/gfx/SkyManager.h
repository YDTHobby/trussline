/*
    This source file is part of Trussline

    Trussline is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.
*/

/// @file
/// @brief Owned procedural sky, replacing Caelum (ROADMAP 6.3).
///
/// Caelum was an LGPLv3 dependency carrying eight Cg shaders, and Cg cannot
/// ship in a GPLv3 binary on Android at all (AGENTS.md hard constraint 3). The
/// planned SkyX swap turned out to crash the reference GPU driver (R-28), so
/// this is the third option: a small analytic sky we own outright.
///
/// It is deliberately modest - a time-of-day gradient, a sun disc with a
/// scattering lobe, and an optional procedural cloud band. No render targets,
/// no lookup textures, no vendored library. That is both the cheapest thing on
/// a tiler and the least code to keep working.

#pragma once

#include "Application.h"

#include <OgreColourValue.h>
#include <OgreMaterial.h>
#include <OgreVector3.h>

#include <string>

namespace Ogre {
    class Light;
    class SceneNode;
    class Entity;
}

namespace RoR {

/// @addtogroup Gfx
/// @{

class SkyManager
{
public:
    SkyManager();
    ~SkyManager();

    /// Applies a terrain's requested fog range. Negative values mean "keep the
    /// derived default", matching how the old Caelum script hook behaved.
    void         ApplyTerrainSettings(int fog_start = -1, int fog_end = -1);

    Ogre::Light* GetSkyMainLight()             { return m_sun_light; }
    void         SetSkyTimeFactor(float f)     { m_time_factor = f; }
    float        GetSkyTimeFactor() const      { return m_time_factor; }

    /// Time of day as a fraction of a day, matching Caelum's Julian-day API
    /// closely enough for the savegame and menubar call sites.
    double       GetTime() const               { return m_day_fraction; }
    void         SetTime(double time);

    std::string  GetPrettyTime() const;         //!< "HH:MM:SS"

    bool         UpdateSky(float dt);
    void         NotifySkyCameraChanged(Ogre::Camera* cam);

private:
    void CreateDome();
    void UpdateSunAndColours();
    void ApplyDrawOrder();   //!< Late-with-depth-test vs early-unconditional; see `gfx_sky_late`.

    Ogre::SceneNode*   m_dome_node = nullptr;
    Ogre::Entity*      m_dome_entity = nullptr;
    Ogre::Light*       m_sun_light = nullptr;
    Ogre::MaterialPtr  m_material;

    int    m_draw_order_applied = -1;  //!< Last `gfx_sky_late` value pushed to OGRE; -1 = never.

    double m_day_fraction = 0.5;   //!< 0 = midnight, 0.5 = noon
    float  m_time_factor = 1.0f;
    float  m_elapsed = 0.f;
    int    m_fog_start = -1;
    int    m_fog_end = -1;
};

/// @} // addtogroup Gfx

} // namespace RoR
