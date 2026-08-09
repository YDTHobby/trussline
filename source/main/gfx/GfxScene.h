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

/// @file
/// @author Petr Ohlidal
/// @date   05/2018

#pragma once

#include "CameraManager.h"
#include "ForwardDeclarations.h"
#include "EnvironmentMap.h" // RoR::GfxEnvmap
#include "GfxData.h"
#include "SimBuffers.h"
#include "Skidmark.h"

#include <map>
#include <string>
#include <memory>

// Forward-declared rather than including OgreRTShaderSystem.h - this header is
// pulled in widely and the RTSS headers are heavy.
namespace Ogre { namespace RTShader { class ShaderGenerator; } }

namespace RoR {

/// @addtogroup Gfx
/// @{

class SchemeResolverListener; //!< Defined in GfxScene.cpp; creates RTSS techniques on demand.
class TonemapSRSFactory;      //!< Defined in gfx/TonemapSRS.h.

/// Provides a 3D graphical representation of the simulation
/// Idea: simulation runs at it's own constant rate, scene updates and rendering run asynchronously.
class GfxScene
{
public:

    // Terrain uses a deliberately one-light RTSS shader on mobile. Keep its
    // directional light on a private mask bit so nearby vehicle lamps cannot
    // displace the sun from that single shader slot.
    //
    // The low bit is NOT decoration. OGRE derives the shadow-caster viewport's
    // *visibility* mask from the casting light's *light* mask -
    // `shadowView->setVisibilityMask(light->getLightMask() & vp->getVisibilityMask())`
    // in OgreTextureShadowRenderer.cpp - so the two masks are one field as far
    // as the shadow pass is concerned. RoR gives every movable the visibility
    // flag `DEPTHMAP_ENABLED` (bit 0, ContentManager.cpp), so a sun holding only
    // bit 31 ANDs to zero against every vehicle and silently renders an empty
    // shadow map. `DEPTHMAP_DISABLED` (bit 1) stays excluded, which is correct:
    // particles and flares carry it precisely so they do not cast. Bit 31
    // remains exclusive to the sun, so the one-light separation above is intact.
    // Kept in sync by the static_assert in GfxScene.cpp.
    //
    // That low bit belongs on the *light* and nowhere else. The terrain pass
    // needs the complementary mask: OGRE lights a pass when
    // `light_mask & pass_mask` is non-zero, so a pass asking for 0x80000001
    // matches every scene light on bit 0 and the separation collapses - which
    // is how V-187 saw the terrain around a newly spawned vehicle go black
    // while distant terrain stayed lit. The one shader slot had been taken by
    // an unlit headlamp. The pass therefore asks for bit 31 alone; only the sun
    // carries it.
    enum : uint32_t
    {
        SCENE_LIGHT_MASK             = 0x7fffffffu,
        TERRAIN_MAIN_LIGHT_MASK      = 0x80000001u, //!< on the sun `Light`
        TERRAIN_MAIN_LIGHT_PASS_MASK = 0x80000000u  //!< on the terrain `Pass`
    };

    void           Init();

    /// Make materials that name unavailable GPU programs renderable again by
    /// dropping those references and letting RTSS shade the pass state
    /// underneath. Aimed at downloaded mods carrying Cg, which this build
    /// deliberately does not load; returns how many materials were recovered.
    ///
    /// Must be *swept* rather than handled lazily: a material with no supported
    /// technique never reaches `MaterialManager::Listener`, because
    /// `Material::getBestTechnique` returns null before consulting it.
    static size_t  SalvageUnsupportedMaterials();


    /// Drop unsatisfiable program references from one material. Only touches
    /// materials with zero supported techniques, so a mod whose shaders do work
    /// is never rewritten.
    static bool    StripUnsupportedProgramRefs(Ogre::Material* material);
    Ogre::RTShader::ShaderGenerator* GetShaderGenerator() { return m_shader_generator; }

    Ogre::Light*   CreateSceneLight();
    Ogre::Light*   CreateSceneLight(const Ogre::String& name);
    void           SetTerrainMainLight(Ogre::Light* light);

    /// @name Particles
    /// @{
    void           CreateDustPools();
    DustPool*      GetDustPool(const char* name);
    void           AdjustParticleSystemTimeFactor(Ogre::ParticleSystem* psys);
    void           SetParticlesVisible(bool visible);
    /// @}

    /// @name Freebeam Gfx
    /// @{
    void           AddFreeBeamGfx(FreeBeamGfxRequest* rq);
    void           ModifyFreeBeamGfx(FreeBeamGfxRequest* rq);
    void           RemoveFreeBeamGfx(FreeBeamGfxID_t id);
    FreeBeamGfxID_t GetFreeBeamGfxNextId() { return m_gfx_freebeam_next_id++; }
    void           UpdateFreeBeamGfx(float dt);
    void           OnFreeForceRemoved(FreeForceID_t id);
    void           OnFreeForceBroken(FreeForceID_t id);
    /// @}

    void           DrawNetLabel(Ogre::Vector3 pos, float cam_dist, std::string const& nick, int colornum);
    void           UpdateActorPrePhysicsVisuals(float dt); //!< Direct physics readers that must run before the async task.
    void           UpdateScene(float dt);
    void           ClearScene();
    void           RegisterGfxActor(RoR::GfxActor* gfx_actor);
    void           RemoveGfxActor(RoR::GfxActor* gfx_actor);
    void           ForceUpdateSingleGfxActor(RoR::GfxActor* gfx_actor);
    void           RegisterGfxCharacter(RoR::GfxCharacter* gfx_character);
    void           RemoveGfxCharacter(RoR::GfxCharacter* gfx_character);
    void           BufferSimulationData(); //!< Run this when simulation is halted
    GameContextSB&     GetSimDataBuffer() { return m_simbuf; }
    GfxEnvmap&     GetEnvMap() { return m_envmap; }
    RoR::SkidmarkConfig* GetSkidmarkConf () { return &m_skidmark_conf; }
    Ogre::SceneManager* GetSceneManager() { return m_scene_manager; }
    std::vector<GfxActor*>& GetGfxActors() { return m_all_gfx_actors; }
    std::vector<GfxCharacter*>& GetGfxCharacters() { return m_all_gfx_characters; }

    static Ogre::Quaternion SpecialGetRotationTo(const Ogre::Vector3& src, const Ogre::Vector3& dest);

private:

    void           InitShaderGenerator();

    std::map<std::string, DustPool *> m_dustpools;
    Ogre::SceneManager*               m_scene_manager = nullptr;
    Ogre::RTShader::ShaderGenerator*  m_shader_generator = nullptr;
    SchemeResolverListener*           m_scheme_resolver = nullptr;
    TonemapSRSFactory*                m_tonemap_srs_factory = nullptr;
    std::vector<GfxActor*>            m_all_gfx_actors;
    std::vector<GfxActor*>            m_live_gfx_actors;
    std::vector<GfxCharacter*>        m_all_gfx_characters;
    RoR::GfxEnvmap                    m_envmap;
    GameContextSB                     m_simbuf;
    SkidmarkConfig                    m_skidmark_conf;

    // Free beams GFX:
    std::vector<FreeBeamGfx>          m_gfx_freebeams;
    FreeBeamGfxID_t                   m_gfx_freebeam_next_id = 0;
    Ogre::SceneNode*                  m_gfx_freebeams_grouping_node = nullptr; //!< Only for nicer scenegraph when viewing through Inspector gadget.
};

/// @} // addtogroup Gfx

} // namespace RoR
