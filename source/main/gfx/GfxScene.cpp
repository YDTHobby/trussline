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

#include "GfxScene.h"
#include "GfxActor.h"
#include "Vec3Ogre.h"

#include "AppContext.h"
#include "Actor.h"
#include "ActorManager.h"
#include "CameraManager.h"
#include "ApproxMath.h"
#include "Console.h"
#include "DustPool.h"
#include "GameContext.h"
#include "GUIManager.h"
#include "GUIUtils.h"
#include "GUI_DirectionArrow.h"
#include "IGfxWater.h"
#include "OverlayWrapper.h"
#include "ShadowManager.h"
#include "SkyManager.h"
#include "TonemapSRS.h"
#include "SkyXManager.h"
#include "TerrainGeometryManager.h"
#include "Terrain.h"
#include "TerrainObjectManager.h"
#include "Utils.h"

#include "imgui_internal.h"

#include <Ogre.h>
#include <RTShaderSystem/OgreRTShaderSystem.h>
#include <RTShaderSystem/OgreShaderRenderState.h>
#include <Terrain/OgreTerrainGroup.h>

using namespace Ogre;
using namespace RoR;

// GfxScene.h cannot see the visibility flags without pulling Application.h into
// a widely-included header, so the coupling it documents is checked here.
static_assert((GfxScene::TERRAIN_MAIN_LIGHT_MASK & RoR::DEPTHMAP_ENABLED) != 0,
    "The sun's light mask doubles as the shadow-caster viewport's visibility mask; "
    "without DEPTHMAP_ENABLED every vehicle is culled out of the shadow map.");
static_assert((GfxScene::TERRAIN_MAIN_LIGHT_MASK & RoR::DEPTHMAP_DISABLED) == 0,
    "Objects flagged DEPTHMAP_DISABLED must stay out of the shadow caster pass.");
static_assert((GfxScene::SCENE_LIGHT_MASK & 0x80000000u) == 0,
    "Bit 31 must stay exclusive to the terrain sun.");
// The asserts above all constrain the *light*. This one constrains the *pass*,
// and it is the one that matters for the one-light terrain shader: any bit the
// terrain pass shares with SCENE_LIGHT_MASK lets a vehicle lamp win the single
// slot and black out the ground around it (V-187).
static_assert((GfxScene::TERRAIN_MAIN_LIGHT_PASS_MASK & GfxScene::SCENE_LIGHT_MASK) == 0,
    "The terrain pass must match the sun and nothing else.");
static_assert((GfxScene::TERRAIN_MAIN_LIGHT_PASS_MASK & GfxScene::TERRAIN_MAIN_LIGHT_MASK) != 0,
    "The terrain pass must still match the sun.");

void GfxScene::CreateDustPools()
{
    ROR_ASSERT(m_dustpools.size() == 0);
    // Preserve every effect on every quality tier, but bound the number of
    // simultaneously active shared emitters. This is a creation-time budget:
    // the normal preset reload/restart notice already covers it, while custom
    // vehicle particle systems remain authored and functional.
    const int budget_percent = Ogre::Math::Clamp(App::gfx_particle_budget->getInt(), 10, 100);
    const auto scaled = [budget_percent](int full_size)
    {
        return std::max(1, (full_size * budget_percent + 99) / 100);
    };
    m_dustpools["dust"]   = new DustPool(m_scene_manager, "tracks/Dust",   scaled(20));
    m_dustpools["clump"]  = new DustPool(m_scene_manager, "tracks/Clump",  scaled(20));
    m_dustpools["sparks"] = new DustPool(m_scene_manager, "tracks/Sparks", scaled(10));
    m_dustpools["drip"]   = new DustPool(m_scene_manager, "tracks/Drip",   scaled(50));
    m_dustpools["splash"] = new DustPool(m_scene_manager, "tracks/Splash", scaled(20));
    m_dustpools["ripple"] = new DustPool(m_scene_manager, "tracks/Ripple", scaled(20));
    RoR::LogFormat("[RoR|Gfx] Particle pool budget: %d%% (%d shared emitters)",
        budget_percent, scaled(20) * 4 + scaled(10) + scaled(50));
}

void GfxScene::ClearScene()
{
    // Delete dustpools
    for (auto itor : m_dustpools)
    {
        itor.second->Discard(m_scene_manager);
        delete itor.second;
    }
    m_dustpools.clear();

    // Delete game elements
    m_all_gfx_actors.clear();
    m_all_gfx_characters.clear();

    // Wipe scene manager
    m_scene_manager->clearScene();
    m_gfx_freebeams_grouping_node = nullptr;

    // Recover from the wipe
    App::GetCameraManager()->ReCreateCameraNode();
    App::GetGuiManager()->DirectionArrow.CreateArrow();
    m_gfx_freebeams_grouping_node = m_scene_manager->getRootSceneNode()->createChildSceneNode("FreeBeam Visuals");
}

/// Creates a shader-generated technique on demand for any material asked for in
/// a scheme it does not have.
///
/// RTSS does not retrofit materials by itself. Setting a viewport's material
/// scheme only *requests* shader-generated techniques; something has to answer
/// the request. OgreBites ships SGTechniqueResolverListener for exactly this,
/// but RoR does not use Bites, so we need our own.
///
/// Without it, an untouched fixed-function material is simply not found in the
/// shader scheme and falls back to its fixed-function technique. That is
/// survivable on Direct3D 9 and OpenGL, and fatal on Vulkan, which has no
/// fixed-function pipeline at all:
///
///   InvalidStateException: RenderSystem does not support FixedFunction, but
///   technique of '<name>' has no Vertex Shader.
///
/// So this listener is not a desktop nicety - it is the mechanism that converts
/// RoR's ~350 fixed-function materials for Android, without hand-writing a
/// single shader.
class RoR::SchemeResolverListener : public Ogre::MaterialManager::Listener
{
public:
    explicit SchemeResolverListener(Ogre::RTShader::ShaderGenerator* gen) : m_shader_generator(gen) {}

    Ogre::Technique* handleSchemeNotFound(unsigned short /*index*/, const Ogre::String& scheme_name,
        Ogre::Material* original_material, unsigned short /*lod_index*/,
        const Ogre::Renderable* /*rend*/) override
    {
        if (scheme_name != Ogre::MSN_SHADERGEN)
            return nullptr;

        // createShaderBasedTechnique() searches getSupportedTechniques(), so an
        // unloaded material yields nothing and it returns false with no
        // diagnostic whatsoever. Load first. (Found the hard way in Spike A.)
        if (!original_material->isLoaded())
        {
            original_material->load();
        }

        if (!m_shader_generator->createShaderBasedTechnique(
                *original_material, Ogre::MaterialManager::DEFAULT_SCHEME_NAME, scheme_name))
        {
            // Nothing to build a shader technique *from*. The usual cause is a
            // downloaded mod whose material names GPU programs this build cannot
            // supply - overwhelmingly Cg, which ~15 years of community content
            // ships and which Trussline deliberately does not load (LEGAL.md).
            // An unsupported technique leaves `getSupportedTechniques()` empty,
            // so RTSS has no source pass and the surface renders blank.
            //
            // Salvaging it is worth more than failing it: the texture units and
            // blending in those passes are ordinary state that RTSS can shade
            // perfectly well. The mod loses its custom shader effect and gets a
            // correctly-lit standard surface instead of a white hole.
            //
            // NOTE: a material with *no* supported technique never reaches this
            // listener at all - `Material::getBestTechnique` returns null before
            // consulting it when `mSupportedTechniques` is empty. That case is
            // handled up front by `GfxScene::SalvageUnsupportedMaterials()`,
            // which runs after each content group is initialised. This branch
            // only catches the narrower case where something is supported but
            // RTSS still could not build from it.
            if (!GfxScene::StripUnsupportedProgramRefs(original_material))
            {
                return nullptr;
            }
            if (!m_shader_generator->createShaderBasedTechnique(
                    *original_material, Ogre::MaterialManager::DEFAULT_SCHEME_NAME, scheme_name))
            {
                return nullptr;
            }
        }

        m_shader_generator->validateMaterial(scheme_name, *original_material);

        for (Ogre::Technique* tech : original_material->getTechniques())
        {
            if (tech->getSchemeName() == scheme_name)
                return tech;
        }
        return nullptr;
    }

private:
    Ogre::RTShader::ShaderGenerator* m_shader_generator = nullptr;
};

bool GfxScene::StripUnsupportedProgramRefs(Ogre::Material* material)
{
    if (material->getNumSupportedTechniques() > 0)
        return false; // Something already works; leave the author's intent alone.

    bool stripped = false;
    for (Ogre::Technique* tech : material->getTechniques())
    {
        for (Ogre::Pass* pass : tech->getPasses())
        {
            // `hasGpuProgram` covers the ref regardless of whether the named
            // program failed to compile or was never created at all.
            const Ogre::GpuProgramType types[] = {
                Ogre::GPT_VERTEX_PROGRAM, Ogre::GPT_FRAGMENT_PROGRAM, Ogre::GPT_GEOMETRY_PROGRAM };
            for (Ogre::GpuProgramType type : types)
            {
                if (!pass->hasGpuProgram(type))
                    continue;
                pass->setGpuProgram(type, Ogre::BLANKSTRING);
                stripped = true;
            }
        }
    }

    if (!stripped)
        return false;

    const std::string reason = material->getUnsupportedTechniquesExplanation();

    // Recompile so the techniques are re-evaluated now the refs are gone.
    material->compile();

    const bool recovered = material->getNumSupportedTechniques() > 0;
    RoR::LogFormat("[RoR|Gfx] Material '%s' named GPU programs this build cannot supply "
                   "(Cg is deliberately not loaded); stripped them and %s. Original reason: %s",
        material->getName().c_str(),
        recovered ? "recovered a shadeable technique" : "it is still unsupported",
        reason.c_str());

    return recovered;
}

size_t GfxScene::SalvageUnsupportedMaterials()
{
    // Runs after a content group is initialised, because a material with *no*
    // supported technique never reaches the scheme-not-found listener at all -
    // `Material::getBestTechnique` short-circuits on an empty supported list.
    // That is precisely the shape a downloaded mod takes when its Cg programs
    // cannot be created, so it has to be swept for rather than waited for.
    // Snapshot first. The body compiles materials, and compiling one is not
    // contractually forbidden from touching the manager's map; holding a live
    // iterator across that is a dangling-iterator bug waiting for an allocator
    // that happens to reuse the memory.
    std::vector<Ogre::MaterialPtr> materials;
    for (const auto& entry : Ogre::MaterialManager::getSingleton().getResourceIterator())
    {
        materials.push_back(Ogre::static_pointer_cast<Ogre::Material>(entry.second));
    }

    size_t recovered = 0;
    for (const Ogre::MaterialPtr& material : materials)
    {
        if (!material)
            continue;

        // `compile()`, NOT `load()`. Materials are compiled lazily on first
        // `getBestTechnique()`, so before that `getNumSupportedTechniques()`
        // reads 0 for *every* material, supportable or not - there is nothing
        // to test until something compiles them. `load()` does compile (via
        // `Material::prepareImpl`), but it then runs `loadImpl()`, which loads
        // every technique it just found supported: every texture of every
        // material in the manager, uploaded to the GPU, on every content-group
        // init, for materials the scene may never render. `compile()` is the
        // half we actually need and it touches no device resources.
        //
        // Found by the x86_64/SwiftShader run (V-152): that force-load walked
        // into an ASTC upload that faults inside OGRE's Vulkan
        // `blitFromMemory`, taking terrain load down with SIGSEGV.
        //
        // Gated on the count so an already-compiled material is never
        // recompiled - `compile()` re-runs `autoManageTextureUnits` pass
        // splitting, which is not something to redo over an already-split
        // technique.
        if (material->getNumSupportedTechniques() == 0)
        {
            material->compile();
        }
        if (material->getNumSupportedTechniques() > 0)
            continue;

        if (GfxScene::StripUnsupportedProgramRefs(material.get()))
        {
            ++recovered;
        }
    }

    if (recovered > 0)
    {
        RoR::LogFormat("[RoR|Gfx] Recovered %u otherwise-blank material(s) by dropping "
                       "unsupported GPU program references.", static_cast<unsigned>(recovered));
    }
    return recovered;
}

void GfxScene::Init()
{
    ROR_ASSERT(!m_scene_manager);
    m_scene_manager = App::GetAppContext()->GetOgreRoot()->createSceneManager();

    this->InitShaderGenerator();

    m_gfx_freebeams_grouping_node = m_scene_manager->getRootSceneNode()->createChildSceneNode("FreeBeam Visuals");

    m_skidmark_conf.LoadDefaultSkidmarkDefs();
}

Ogre::Light* GfxScene::CreateSceneLight()
{
    Ogre::Light* light = m_scene_manager->createLight();
    light->setLightMask(SCENE_LIGHT_MASK);
    return light;
}

Ogre::Light* GfxScene::CreateSceneLight(const Ogre::String& name)
{
    Ogre::Light* light = m_scene_manager->createLight(name);
    light->setLightMask(SCENE_LIGHT_MASK);
    return light;
}

void GfxScene::SetTerrainMainLight(Ogre::Light* main_light)
{
    // Sky plugins create their lights internally, before Terrain identifies
    // which one is the sun. Normalise every existing light first; lights born
    // later go through CreateSceneLight() and inherit the scene-only mask.
    const Ogre::SceneManager::MovableObjectMap& lights =
        m_scene_manager->getMovableObjects(Ogre::MOT_LIGHT);
    for (const auto& entry : lights)
    {
        static_cast<Ogre::Light*>(entry.second)->setLightMask(SCENE_LIGHT_MASK);
    }

    if (main_light != nullptr)
    {
        main_light->setLightMask(TERRAIN_MAIN_LIGHT_MASK);
        RoR::LogFormat("[RoR|Gfx] Reserved terrain main light '%s' (mask 0x%08x)",
            main_light->getName().c_str(), TERRAIN_MAIN_LIGHT_MASK);
    }
}

void GfxScene::InitShaderGenerator()
{
    // RTSS shipped with RoR as dormant content for years but was never switched
    // on: ResourcePack::RTSHADER was declared and never registered, and
    // ShaderGenerator::initialize() was called nowhere. Cg carried the shader
    // load instead. Turning RTSS on is what lets Cg go, and Android has no Cg.
    //
    // It is also a hard requirement now rather than a future plan: OGRE 14's
    // TerrainMaterialGeneratorA, which replaced RoR's vendored terrain fork,
    // generates its shaders through RTSS and refuses to work without it -
    // "Shader generation not possible: RTSS is not initialized."
    if (!Ogre::RTShader::ShaderGenerator::initialize())
    {
        RoR::LogFormat("[RoR|Gfx] RTSS failed to initialize - terrain and shader-based materials will not render");
        return;
    }

    m_shader_generator = Ogre::RTShader::ShaderGenerator::getSingletonPtr();
    m_shader_generator->addSceneManager(m_scene_manager);

    // Declare the scene's single light up front. RTSS only raises a scheme's
    // light count when it first *renders* and sees a light, which is after the
    // terrain and any load-time material has already been generated - and two
    // sub-render states degrade silently at count zero rather than failing:
    // `IntegratedPSSM3::preAddToRenderState` drops the shadow term outright
    // (V-140), and `CookTorranceLighting::addFunctionInvocations` emits no
    // lighting call at all, which would leave a ported PBR material flat
    // ambient. Generation order must not decide whether a material is lit. The
    // scene is single-light by design at this tier (V-100/V-123), so declaring
    // one is honest rather than a guess.
    m_shader_generator->getRenderState(Ogre::MSN_SHADERGEN)->setLightCount(1);

    // ROADMAP 6.4 tonemapping. Registered as a scheme-wide sub-render-state so
    // it reaches every generated material - terrain, vehicles, props - without
    // a single material script naming it. Kept per-material rather than as a
    // full-screen post pass on purpose: see TonemapSRS.h.
    if (App::gfx_tonemap->getBool())
    {
        m_tonemap_srs_factory = new TonemapSRSFactory();
        m_shader_generator->addSubRenderStateFactory(m_tonemap_srs_factory);

        Ogre::RTShader::SubRenderState* tonemap =
            m_shader_generator->createSubRenderState(TonemapSRS::Type);
        m_shader_generator->getRenderState(Ogre::MSN_SHADERGEN)
            ->addTemplateSubRenderState(tonemap);

        RoR::LogFormat("[RoR|Gfx] tonemapping enabled (exposure %.2f, grade %.2f, saturation %.2f)",
            App::gfx_tonemap_exposure->getFloat(), App::gfx_tonemap_grade->getFloat(),
            App::gfx_tonemap_saturation->getFloat());
    }

    m_scheme_resolver = new SchemeResolverListener(m_shader_generator);
    Ogre::MaterialManager::getSingleton().addListener(m_scheme_resolver);

    RoR::LogFormat("[RoR|Gfx] RTSS initialized (target language: %s)",
        m_shader_generator->getTargetLanguage().c_str());
}

void GfxScene::UpdateScene(float dt)
{
    // NOTE: The `dt` parameter here is simulation time (0 when paused), not real time!
    // ================================================================================

    GfxActor::ResetFrameFlexbodyTimers();

    // Actors - start threaded tasks
    for (GfxActor* gfx_actor: m_live_gfx_actors)
    {
        gfx_actor->UpdateFlexbodies(); // Push flexbody tasks to threadpool
        gfx_actor->UpdateWheelVisuals(); // Push flexwheel tasks to threadpool
    }

    // Var
    GfxActor* player_gfx_actor = nullptr;
    if (m_simbuf.simbuf_player_actor != nullptr)
    {
        player_gfx_actor = m_simbuf.simbuf_player_actor->GetGfxActor();
    }

    // FOV
    if (m_simbuf.simbuf_camera_behavior != CameraManager::CAMERA_BEHAVIOR_STATIC)
    {
        float fov = (m_simbuf.simbuf_camera_behavior == CameraManager::CAMERA_BEHAVIOR_VEHICLE_CINECAM)
            ? App::gfx_fov_internal->getFloat() : App::gfx_fov_external->getFloat();
        RoR::App::GetCameraManager()->GetCamera()->setFOVy(Ogre::Degree(fov));
    }

    // Particle movement (generation runs before physics restarts in UpdateActorPrePhysicsVisuals()).
    if (App::gfx_particles_mode->getInt() == 1)
    {
        for (auto itor : m_dustpools)
        {
            itor.second->update();
        }
    }

    // Realtime reflections on player vehicle
    // IMPORTANT: Toggles visibility of all meshes -> must be done before any other visibility control is evaluated (i.e. aero propellers)
    if (player_gfx_actor != nullptr)
    {
        // Safe to be called here, only modifies OGRE objects, doesn't read any physics state.
        m_envmap.UpdateEnvMap(player_gfx_actor->GetSimDataBuffer().simbuf_pos, player_gfx_actor);
    }

    // Terrain - animated meshes and paged geometry
    App::GetGameContext()->GetTerrain()->getObjectManager()->UpdateTerrainObjects(dt);

    // Terrain - lightmap; TODO: ported as-is from Terrain::update(), is it needed? ~ only_a_ptr, 05/2018
    App::GetGameContext()->GetTerrain()->getGeometryManager()->UpdateMainLightPosition(); // TODO: Is this necessary? I'm leaving it here just in case ~ only_a_ptr, 04/2017

    // Terrain - water
    auto water = App::GetGameContext()->GetTerrain()->getWater();
    auto gfx_water = App::GetGameContext()->GetTerrain()->getGfxWater();
    if (water)
    {
        if (player_gfx_actor != nullptr)
        {
            gfx_water->SetReflectionPlaneHeight(water->CalcWavesHeight(ToVec3(player_gfx_actor->GetSimDataBuffer().simbuf_pos)));
        }
        else
        {
            gfx_water->SetReflectionPlaneHeight(water->GetStaticWaterHeight());
        }
        gfx_water->FrameStepWater(dt);
    }

    // Terrain - sky
    SkyManager* sky = App::GetGameContext()->GetTerrain()->getSkyManager();
    if (sky != nullptr)
    {
        sky->UpdateSky(dt);
    }

    SkyXManager* skyx_man = App::GetGameContext()->GetTerrain()->getSkyXManager();
    if (skyx_man != nullptr)
    {
       skyx_man->update(dt); // Light update
    }

    // GUI - race
    if (m_simbuf.simbuf_race_in_progress != m_simbuf.simbuf_race_in_progress_prev)
    {
        if (m_simbuf.simbuf_race_in_progress) // Started
        {
            RoR::App::GetOverlayWrapper()->ShowRacingOverlay();
        }
        else // Ended
        {
            RoR::App::GetOverlayWrapper()->HideRacingOverlay();
        }
    }
    if (m_simbuf.simbuf_race_in_progress)
    {
        RoR::App::GetOverlayWrapper()->UpdateRacingGui(this);
    }

    // GUI - vehicle pressure
    if (m_simbuf.simbuf_player_actor)
    {
        App::GetOverlayWrapper()->UpdatePressureOverlay(m_simbuf.simbuf_player_actor->GetGfxActor());
    }

    // HUD - network labels (always update)
    for (GfxActor* gfx_actor: m_all_gfx_actors)
    {
        gfx_actor->UpdateNetLabels(dt);
    }

    // Player avatars
    for (GfxCharacter* a: m_all_gfx_characters)
    {
        a->UpdateCharacterInScene();
    }

    // Actors - update misc visuals
    for (GfxActor* gfx_actor: m_all_gfx_actors)
    {
        float dt_actor = (!gfx_actor->GetSimDataBuffer().simbuf_physics_paused) ? dt : 0.f;
        if (gfx_actor->GetSimDataBuffer().simbuf_actor_state < ActorState::LOCAL_SLEEPING)
        {
            gfx_actor->UpdateRods();
            gfx_actor->UpdateCabMesh();
            gfx_actor->UpdateAirbrakes();
            gfx_actor->UpdateCParticles();
            gfx_actor->UpdateExhausts();
            gfx_actor->UpdateAeroEngines();
            gfx_actor->UpdatePropAnimations(dt_actor);
        }
        // Beacon flares must always be updated
        gfx_actor->UpdateProps(dt_actor, (gfx_actor == player_gfx_actor));
        // Blinkers (turn signals) must always be updated
        gfx_actor->UpdateFlares(dt_actor, (gfx_actor == player_gfx_actor));
    }
    if (player_gfx_actor != nullptr)
    {
        float dt_actor = (!player_gfx_actor->GetSimDataBuffer().simbuf_physics_paused) ? dt : 0.f;
        player_gfx_actor->UpdateVideoCameras(dt_actor);

        // The old-style render-to-texture dashboard (based on OGRE overlays)
        const ActorSB& player_simbuf = player_gfx_actor->GetSimDataBuffer();
        if (player_simbuf.simbuf_driveable == TRUCK && player_simbuf.simbuf_has_engine)
        {
            RoR::App::GetOverlayWrapper()->UpdateLandVehicleHUD(player_gfx_actor);
        }
        else if (player_simbuf.simbuf_driveable == AIRPLANE)
        {
            RoR::App::GetOverlayWrapper()->UpdateAerialHUD(player_gfx_actor);
        }
    }

    App::GetGuiManager()->DrawSimGuiBuffered(player_gfx_actor);

    App::GetGameContext()->GetSceneMouse().UpdateVisuals();

    this->UpdateFreeBeamGfx(dt);

    // Actors - finalize threaded tasks
    for (GfxActor* gfx_actor: m_live_gfx_actors)
    {
        gfx_actor->FinishWheelUpdates();
        gfx_actor->FinishFlexbodyTasks();
    }

    // ROADMAP 6.4 bloom, applied live so its cost can be A/B'd without
    // relaunching - the same treatment the 6.1 sorting trade got. The chain is
    // built (see trussline_bloom.compositor) precisely so the bandwidth question
    // has a number rather than an argument.
    {
        static bool s_bloom_active = false;
        const bool want_bloom = App::gfx_bloom->getBool();
        if (want_bloom != s_bloom_active)
        {
            Ogre::Viewport* vp = App::GetAppContext()->GetViewport();
            try
            {
                if (want_bloom && !s_bloom_active)
                {
                    Ogre::CompositorManager::getSingleton().addCompositor(vp, "Trussline/Bloom");
                    Ogre::CompositorManager::getSingleton().setCompositorEnabled(vp, "Trussline/Bloom", true);
                }
                else if (!want_bloom && s_bloom_active)
                {
                    Ogre::CompositorManager::getSingleton().setCompositorEnabled(vp, "Trussline/Bloom", false);
                    Ogre::CompositorManager::getSingleton().removeCompositor(vp, "Trussline/Bloom");
                }
                s_bloom_active = want_bloom;
                RoR::LogFormat("[RoR|Gfx] bloom %s", want_bloom ? "enabled" : "disabled");
            }
            catch (Ogre::Exception& e)
            {
                // A compositor that will not build is a hard stop for this
                // feature, not for the frame - report and stay off.
                RoR::LogFormat("[RoR|Gfx] bloom could not be %s: %s",
                    want_bloom ? "enabled" : "disabled", e.getFullDescription().c_str());
                App::gfx_bloom->setVal(false);
                s_bloom_active = false;
            }
        }
    }

    // ROADMAP 6.1 front-to-back trade, applied live so it can be A/B'd without
    // relaunching. Also reports the render statistics the decision needs:
    // front-to-back should *raise* batch count (less pass grouping) while
    // lowering GPU time if overdraw was the constraint. If batches climb and
    // frame time does not improve, the trade is a loss and stays off.
    {
        const bool want_ftb = App::gfx_sort_front_to_back->getBool();
#ifdef OGRE_HAS_TRUSSLINE_SOLIDS_ORGANISATION
        // Only the Android superbuild's OGRE carries the settable mode; the
        // desktop build takes OGRE from conan unpatched, so this whole switch
        // compiles out there and desktop keeps stock pass-grouped behaviour.
        const auto mode = want_ftb ? Ogre::QueuedRenderableCollection::OM_SORT_ASCENDING
                                   : Ogre::QueuedRenderableCollection::OM_PASS_GROUP;
        if (m_scene_manager->getSolidsOrganisationMode() != mode)
        {
            m_scene_manager->setSolidsOrganisationMode(mode);
            RoR::LogFormat("[RoR|Gfx] solids organisation: %s",
                want_ftb ? "front-to-back (OM_SORT_ASCENDING)" : "pass-grouped (OM_PASS_GROUP)");
        }
#endif

        static int s_overdraw_probe_countdown = 0;
        if (App::diag_overdraw_stats->getBool() && --s_overdraw_probe_countdown <= 0)
        {
            s_overdraw_probe_countdown = 120;

            // Interleaved A/B. Running one variant, relaunching and running the
            // other does not work on this device: the SoC's clocks fall off a
            // cliff ~25-30 s after load and keep drifting with case temperature,
            // so the second run is measured on slower silicon than the first and
            // the difference between variants is buried under the difference
            // between thermal states. (Observed directly: `phys`, which cannot
            // depend on any render setting, moved 8 -> 17 ms between two runs of
            // the same build.) Flipping the variable under test every few
            // samples inside *one* run interleaves the two populations, so slow
            // drift lands on both sides equally and the paired difference
            // survives it.
            //
            // Set `diag_ab_cvar` to the name of a bool CVar to alternate it.
            static int s_ab_block = 0;
            CVar* ab_cvar = nullptr;
            const std::string ab_name = App::diag_ab_cvar->getStr();
            if (!ab_name.empty())
            {
                ab_cvar = App::GetConsole()->cVarFind(ab_name);
                if (ab_cvar != nullptr && ++s_ab_block >= 8) // ~30 s per block
                {
                    s_ab_block = 0;
                    ab_cvar->setVal(!ab_cvar->getBool());
                }
            }
            Ogre::Viewport* vp = App::GetAppContext()->GetViewport();
            const Ogre::RenderTarget::FrameStats& stats =
                App::GetAppContext()->GetRenderWindow()->getStatistics();
            // Physics and sync-wait alongside the render counters, because the
            // interesting question is no longer "how much is the GPU doing" but
            // "does any of it overlap". V-157 inferred a serialized frame from
            // the shape of a resolution sweep; `sync` measured directly is the
            // same claim without the inference. Rule of thumb: sync near zero
            // means physics is hidden behind rendering, sync near `phys` means
            // the frame is end-to-end and the two costs simply add.
            ActorManager* am = App::GetGameContext()->GetActorManager();
            const float phys_ms = am != nullptr ? am->GetLastPhysicsMs() : 0.f;
            const float sync_ms = am != nullptr ? am->GetLastSyncWaitMs() : 0.f;
            const float frame_ms = stats.lastFPS > 0.f ? 1000.f / stats.lastFPS : 0.f;

            RoR::LogFormat("[RoR|Gfx] overdraw probe [%s]: %u tris / %u batches, "
                           "last %.1f fps (avg %.1f, worst %.1f) | frame %.1f ms, "
                           "phys %.1f ms, sync %.1f ms, flexjoin %.1f ms, flexupload %.1f ms"
                           " | ab %s=%s",
                want_ftb ? "front-to-back" : "pass-grouped",
                static_cast<unsigned>(vp->_getNumRenderedFaces()),
                static_cast<unsigned>(vp->_getNumRenderedBatches()),
                stats.lastFPS, stats.avgFPS, stats.worstFPS,
                frame_ms, phys_ms, sync_ms,
                GfxActor::GetFrameFlexbodyJoinMs(), GfxActor::GetFrameFlexbodyUploadMs(),
                ab_cvar != nullptr ? ab_name.c_str() : "none",
                ab_cvar != nullptr ? (ab_cvar->getBool() ? "1" : "0") : "-");

            // Where the camera actually is, against the actor it is supposed to
            // be framing. V-187 twice diagnosed a black frame from what a
            // screenshot looked like and was wrong twice; "inside" is a
            // question about two points and a box, so print the points and the
            // box and stop guessing. `inside` is the plain containment test -
            // if it ever reads 1 in a chase view, the camera is in the bodywork.
            CameraManager* cm = App::GetCameraManager();
            ActorPtr pa = App::GetGameContext()->GetPlayerActor();
            if (cm != nullptr && cm->GetCameraNode() != nullptr)
            {
                const Ogre::Vector3 cam = cm->GetCameraNode()->_getDerivedPosition();
                if (pa != nullptr)
                {
                    const RoR::SimAxisAlignedBox& aab = pa->ar_bounding_box;
                    const Ogre::Vector3 apos = pa->getPosition();
                    const bool inside = !aab.isNull() && aab.contains(RoR::ToVec3(cam));
                    RoR::LogFormat("[RoR|Camera] probe: behavior=%d cam=(%.2f, %.2f, %.2f) "
                                   "actor='%s' pos=(%.2f, %.2f, %.2f) dist=%.2f inside=%d "
                                   "aabb=(%.2f, %.2f, %.2f)-(%.2f, %.2f, %.2f)",
                        static_cast<int>(cm->GetCurrentBehavior()),
                        cam.x, cam.y, cam.z, pa->ar_filename.c_str(),
                        apos.x, apos.y, apos.z, cam.distance(apos), inside ? 1 : 0,
                        aab.getMinimum().x, aab.getMinimum().y, aab.getMinimum().z,
                        aab.getMaximum().x, aab.getMaximum().y, aab.getMaximum().z);
                }
                else
                {
                    RoR::LogFormat("[RoR|Camera] probe: behavior=%d cam=(%.2f, %.2f, %.2f) "
                                   "actor=none",
                        static_cast<int>(cm->GetCurrentBehavior()), cam.x, cam.y, cam.z);
                }
            }

            // Material health, counted rather than guessed at. A material with
            // no supported technique draws nothing; if the count jumps when a
            // mod bundle loads mid-session, that is the V-187 black frame and
            // the names say which materials went. Only loaded materials count -
            // an unloaded one reports zero supported techniques for the boring
            // reason that it has not been compiled yet.
            size_t mat_total = 0, mat_blank = 0;
            std::string blank_names;
            for (const auto& entry : Ogre::MaterialManager::getSingleton().getResourceIterator())
            {
                Ogre::MaterialPtr mat = Ogre::static_pointer_cast<Ogre::Material>(entry.second);
                if (!mat || !mat->isLoaded())
                    continue;
                ++mat_total;
                if (mat->getNumSupportedTechniques() == 0)
                {
                    ++mat_blank;
                    if (mat_blank <= 6)
                    {
                        if (!blank_names.empty())
                            blank_names += ", ";
                        blank_names += mat->getName();
                    }
                }
            }
            RoR::LogFormat("[RoR|Gfx] material probe: %u loaded, %u with no supported technique%s%s",
                static_cast<unsigned>(mat_total), static_cast<unsigned>(mat_blank),
                blank_names.empty() ? "" : " - ", blank_names.c_str());

            // The scene is single-light by design at this tier, so "what is the
            // light doing" has a short answer worth printing. Everything shaded
            // by RTSS goes black in the V-187 repro while the sky - the one
            // surface whose material is built in code rather than generated -
            // survives, which is the shape of a lighting result, not a missing
            // technique. Ambient and the directional lights are the whole input.
            const Ogre::ColourValue amb = m_scene_manager->getAmbientLight();
            std::string suns;
            unsigned light_count = 0;
            for (const auto& entry : m_scene_manager->getMovableObjects(Ogre::MOT_LIGHT))
            {
                Ogre::Light* l = static_cast<Ogre::Light*>(entry.second);
                ++light_count;
                if (l->getType() != Ogre::Light::LT_DIRECTIONAL)
                    continue;
                const Ogre::Vector3 dir = l->getDerivedDirection();
                const Ogre::ColourValue d = l->getDiffuseColour();
                suns += fmt::format(" | '{}' vis={} mask=0x{:08x} pow={:.2f} "
                                    "diff=({:.2f}, {:.2f}, {:.2f}) dir=({:.2f}, {:.2f}, {:.2f})",
                    l->getName(), l->isVisible() ? 1 : 0, l->getLightMask(), l->getPowerScale(),
                    d.r, d.g, d.b, dir.x, dir.y, dir.z);
            }
            RoR::LogFormat("[RoR|Gfx] light probe: %u lights, ambient=(%.3f, %.3f, %.3f)%s",
                light_count, amb.r, amb.g, amb.b, suns.c_str());
        }
    }

    // Base resource groups are parsed after GfxScene::Init (RTSS comes up
    // first, then ror.material and friends), so they cannot be swept during
    // init. Do it once on the first frame; mod bundles get their own sweep as
    // each group is initialised in CacheSystem.
    static bool s_base_materials_salvaged = false;
    if (!s_base_materials_salvaged)
    {
        s_base_materials_salvaged = true;
        GfxScene::SalvageUnsupportedMaterials();
    }

    // Mod-compatibility triage: report exactly how one material resolves under
    // the shadergen scheme. Downloaded mods fail in ways a screenshot cannot
    // distinguish - a blank surface looks the same whether the texture is
    // missing, the technique is unsupported, or the material was never found -
    // so this prints which of those it actually is.
    static bool s_material_probe_done = false;
    if (!s_material_probe_done && !App::diag_material_probe->getStr().empty())
    {
        s_material_probe_done = true;
        const std::string probe_name = App::diag_material_probe->getStr();
        Ogre::MaterialPtr mat = Ogre::MaterialManager::getSingleton().getByName(probe_name);
        if (!mat)
        {
            RoR::LogFormat("[RoR|Gfx] material probe '%s': NOT FOUND in any resource group",
                probe_name.c_str());
        }
        else
        {
            mat->load();
            const size_t supported_before = mat->getNumSupportedTechniques();
            // Asking for the best technique is what triggers the scheme-not-found
            // listener, and therefore the salvage path, exactly as a real render
            // of this material would.
            Ogre::Technique* best = mat->getBestTechnique(0, nullptr);
            RoR::LogFormat("[RoR|Gfx] material probe '%s': techniques=%u supported=%u -> %u, "
                           "best scheme='%s', unsupported reason: %s",
                probe_name.c_str(),
                static_cast<unsigned>(mat->getNumTechniques()),
                static_cast<unsigned>(supported_before),
                static_cast<unsigned>(mat->getNumSupportedTechniques()),
                best ? best->getSchemeName().c_str() : "<none>",
                mat->getUnsupportedTechniquesExplanation().empty()
                    ? "(none)" : mat->getUnsupportedTechniquesExplanation().c_str());
        }
    }

    // Throttled on a frame count rather than `dt`, which is simulation time and
    // stops advancing while paused - the state worth inspecting is often exactly
    // the paused one.
    if (App::diag_shadow_cascade_stats->getBool())
    {
        static int s_shadow_diag_countdown = 0;
        if (--s_shadow_diag_countdown <= 0)
        {
            s_shadow_diag_countdown = 120;
            if (App::GetGameContext()->GetTerrain())
            {
                App::GetGameContext()->GetTerrain()->getShadowManager()->logCascadeDiagnostics();
            }
        }
    }
}

void GfxScene::UpdateActorPrePhysicsVisuals(float dt)
{
    for (GfxActor* gfx_actor: m_all_gfx_actors)
    {
        const ActorSB& simbuf = gfx_actor->GetSimDataBuffer();
        if (simbuf.simbuf_actor_state < ActorState::LOCAL_SLEEPING)
        {
            // FlexAirfoil's deformation/control state is written by the solver
            // and is not part of ActorSB. Consume it while physics is halted.
            gfx_actor->UpdateWingMeshes();
        }

        if (App::gfx_particles_mode->getInt() == 1)
        {
            // Particle generation reads detailed collision and water state
            // directly from nodes. Consume it before the asynchronous task too.
            const float dt_actor = (!simbuf.simbuf_physics_paused) ? dt : 0.f;
            gfx_actor->UpdateParticles(dt_actor);
        }
    }
}

void GfxScene::SetParticlesVisible(bool visible)
{
    for (auto itor : m_dustpools)
    {
        itor.second->setVisible(visible);
    }
}

DustPool* GfxScene::GetDustPool(const char* name)
{
    auto found = m_dustpools.find(name);
    if (found != m_dustpools.end())
    {
        return found->second;
    }
    else
    {
        return nullptr;
    }
}

void GfxScene::RegisterGfxActor(RoR::GfxActor* gfx_actor)
{
    m_all_gfx_actors.push_back(gfx_actor);

    // A spawned actor can bring materials the reflection probe's "is anyone
    // sampling this?" scan has not seen - a chrome-bodied mod truck is exactly
    // the case the skip must not break - so make the next update re-scan.
    m_envmap.InvalidateSampledCache();
}

void GfxScene::BufferSimulationData()
{
    m_simbuf.simbuf_player_actor = App::GetGameContext()->GetPlayerActor();
    m_simbuf.simbuf_character_pos = App::GetGameContext()->GetPlayerCharacter()->getPosition();
    m_simbuf.simbuf_sim_paused = App::GetGameContext()->GetActorManager()->IsSimulationPaused();
    m_simbuf.simbuf_sim_speed = App::GetGameContext()->GetActorManager()->GetSimulationSpeed();
    m_simbuf.simbuf_camera_behavior = App::GetCameraManager()->GetCurrentBehavior();

    // Race system
    m_simbuf.simbuf_race_time = App::GetGameContext()->GetRaceSystem().GetRaceTime();
    m_simbuf.simbuf_race_best_time = App::GetGameContext()->GetRaceSystem().GetRaceBestTime();
    m_simbuf.simbuf_race_time_diff = App::GetGameContext()->GetRaceSystem().GetRaceTimeDiff();
    m_simbuf.simbuf_race_in_progress_prev = m_simbuf.simbuf_race_in_progress;
    m_simbuf.simbuf_race_in_progress = App::GetGameContext()->GetRaceSystem().IsRaceInProgress();
    m_simbuf.simbuf_dir_arrow_target = App::GetGameContext()->GetRaceSystem().GetDirArrowTarget();
    m_simbuf.simbuf_dir_arrow_text = App::GetGameContext()->GetRaceSystem().GetDirArrowText();
    m_simbuf.simbuf_dir_arrow_visible = App::GetGameContext()->GetRaceSystem().IsDirArrowVisible();

    m_live_gfx_actors.clear();
    for (GfxActor* a: m_all_gfx_actors)
    {
        if (a->IsActorLive() || !a->IsActorInitialized())
        {
            a->UpdateSimDataBuffer();
            m_live_gfx_actors.push_back(a);
            a->InitializeActor();
        }
    }

    for (GfxCharacter* a: m_all_gfx_characters)
    {
        a->BufferSimulationData();
    }
}

void GfxScene::RemoveGfxActor(RoR::GfxActor* remove_me)
{
    auto itor = std::remove(m_all_gfx_actors.begin(), m_all_gfx_actors.end(), remove_me);
    if (itor != m_all_gfx_actors.end())
    {
        m_all_gfx_actors.erase(itor, m_all_gfx_actors.end());
    }
}

void GfxScene::ForceUpdateSingleGfxActor(RoR::GfxActor* gfx_actor)
{
    // Do the work `UpdateScene()` would, but for a single actor.
    // Needed for i.e. terrain editor mode.
    // ------------------------------------------------------

    // Start threaded stuff
    gfx_actor->UpdateFlexbodies(); // Push flexbody tasks to threadpool
    gfx_actor->UpdateWheelVisuals(); // Push flexwheel tasks to threadpool

    // Do sync stuff
    gfx_actor->UpdateRods();
    gfx_actor->UpdateCabMesh();
    gfx_actor->UpdateWingMeshes();
    gfx_actor->UpdateAirbrakes();

    // Finish threaded stuff
    gfx_actor->FinishWheelUpdates();
    gfx_actor->FinishFlexbodyTasks();
}

void GfxScene::RegisterGfxCharacter(RoR::GfxCharacter* gfx_character)
{
    m_all_gfx_characters.push_back(gfx_character);
}

void GfxScene::RemoveGfxCharacter(RoR::GfxCharacter* remove_me)
{
    auto itor = std::remove(m_all_gfx_characters.begin(), m_all_gfx_characters.end(), remove_me);
    if (itor != m_all_gfx_characters.end())
    {
        m_all_gfx_characters.erase(itor, m_all_gfx_characters.end());
    }
}

void GfxScene::DrawNetLabel(Ogre::Vector3 scene_pos, float cam_dist, std::string const& nick, int colornum)
{
#if USE_SOCKETW

        // this ensures that the nickname is always in a readable size
        float font_size = std::max(0.6, cam_dist / 40.0);
        std::string caption;
        if (cam_dist > 1000) // 1000 ... vlen
        {
            caption =
                nick + " (" + TOSTRING((float)(ceil(cam_dist / 100) / 10.0) ) + " km)";
        }
        else if (cam_dist > 20) // 20 ... vlen ... 1000
        {
            caption =
                nick + " (" + TOSTRING((int)cam_dist) + " m)";
        }
        else // 0 ... vlen ... 20
        {
            caption = nick;
        }

        // draw with DearIMGUI

    ImVec2 screen_size = ImGui::GetIO().DisplaySize;
    World2ScreenConverter world2screen(
        App::GetCameraManager()->GetCamera()->getViewMatrix(true), App::GetCameraManager()->GetCamera()->getProjectionMatrix(), Ogre::Vector2(screen_size.x, screen_size.y));

    Ogre::Vector3 pos_xyz = world2screen.Convert(scene_pos);

    // only draw when in front of camera
    if (pos_xyz.z < 0.f)
    {
        // Align position to whole pixels, to minimize jitter.
        ImVec2 pos((int)pos_xyz.x+0.5, (int)pos_xyz.y+0.5);

        ImVec2 text_size = ImGui::CalcTextSize(caption.c_str());
        GUIManager::GuiTheme const& theme = App::GetGuiManager()->GetTheme();

        ImDrawList* drawlist = GetImDummyFullscreenWindow();
        ImGuiContext* g = ImGui::GetCurrentContext();

        ImVec2 text_pos(pos.x - ((text_size.x / 2)), pos.y - ((text_size.y / 2)));

        // Draw background rectangle
        const float PADDING = 4.f;
        drawlist->AddRectFilled(
            text_pos - ImVec2(PADDING, PADDING),
            text_pos + text_size + ImVec2(PADDING, PADDING),
            ImColor(theme.semitransparent_window_bg),
            ImGui::GetStyle().WindowRounding);

        // draw colored text
        Ogre::ColourValue color = App::GetNetwork()->GetPlayerColor(colornum);
        ImVec4 text_color(color.r, color.g, color.b, 1.f);
        drawlist->AddText(g->Font, g->FontSize, text_pos, ImColor(text_color), caption.c_str());
    }

#endif // USE_SOCKETW
}

void GfxScene::AdjustParticleSystemTimeFactor(Ogre::ParticleSystem* psys)
{
    float speed_factor = 0.f;
    if (App::sim_state->getEnum<SimState>() == SimState::RUNNING && !App::GetGameContext()->GetActorManager()->IsSimulationPaused())
    {
        speed_factor = m_simbuf.simbuf_sim_speed;
    }

    psys->setSpeedFactor(speed_factor);
}

void GfxScene::AddFreeBeamGfx(FreeBeamGfxRequest* rq)
{
    auto itor = std::find_if(m_gfx_freebeams.begin(), m_gfx_freebeams.end(),
        [rq](const FreeBeamGfx& obj) { return obj.fbx_id == rq->fbr_id; });
    if (itor != m_gfx_freebeams.end())
    {
        App::GetConsole()->putMessage(Console::CONSOLE_MSGTYPE_INFO, Console::CONSOLE_SYSTEM_WARNING,
            fmt::format("FreeBeamGfx with ID %d already exists, ignoring request.",rq->fbr_id));
        return;
    }

    FreeBeamGfx obj;
    obj.fbx_id = rq->fbr_id;
    obj.fbx_freeforce_primary = rq->fbr_freeforce_primary;
    obj.fbx_freeforce_secondary = rq->fbr_freeforce_secondary;
    obj.fbx_diameter = rq->fbr_diameter;

    Ogre::Entity* e = m_scene_manager->createEntity(fmt::format("FreeBeamGfx_{}", rq->fbr_id), rq->fbr_mesh_name);
    e->setMaterialName(rq->fbr_material_name);

    obj.fbx_scenenode = m_gfx_freebeams_grouping_node->createChildSceneNode(fmt::format("FreeBeamGfx_{}", rq->fbr_id));
    obj.fbx_scenenode->setScale(rq->fbr_diameter, -1, rq->fbr_diameter);
    obj.fbx_scenenode->attachObject(e);

    m_gfx_freebeams.push_back(obj);
}

void GfxScene::ModifyFreeBeamGfx(FreeBeamGfxRequest* rq)
{
    auto itor = std::find_if(m_gfx_freebeams.begin(), m_gfx_freebeams.end(),
        [rq](const FreeBeamGfx& obj) { return obj.fbx_id == rq->fbr_id; });
    if (itor == m_gfx_freebeams.end())
    {
        App::GetConsole()->putMessage(Console::CONSOLE_MSGTYPE_INFO, Console::CONSOLE_SYSTEM_WARNING,
            fmt::format("FreeBeamGfx with ID %d not found, ignoring request.", rq->fbr_id));
        return;
    }

    FreeBeamGfx& obj = *itor;
    this->RemoveFreeBeamGfx(rq->fbr_id);
    this->AddFreeBeamGfx(rq);
}

void GfxScene::RemoveFreeBeamGfx(FreeBeamGfxID_t id)
{
    auto itor = std::find_if(m_gfx_freebeams.begin(), m_gfx_freebeams.end(),
        [id](const FreeBeamGfx& obj) { return obj.fbx_id == id; });
    if (itor == m_gfx_freebeams.end())
    {
        App::GetConsole()->putMessage(Console::CONSOLE_MSGTYPE_INFO, Console::CONSOLE_SYSTEM_WARNING,
            fmt::format("FreeBeamGfx with ID %d not found, ignoring request.", id));
        return;
    }

    FreeBeamGfx& obj = *itor;
    m_scene_manager->destroyEntity((Ogre::Entity*)obj.fbx_scenenode->getAttachedObject(0));
    m_gfx_freebeams_grouping_node->removeChild(obj.fbx_scenenode);
    m_gfx_freebeams.erase(itor);
}

void GfxScene::UpdateFreeBeamGfx(float dt)
{
    for (FreeBeamGfx& freebeam : m_gfx_freebeams)
    {
        // Sanity checks - primary freeforce
        ROR_ASSERT(freebeam.fbx_id != FREEBEAMGFXID_INVALID);
        ROR_ASSERT(freebeam.fbx_freeforce_primary != FREEFORCEID_INVALID);
        ActorManager::FreeForceVec_t::iterator itor;
        const bool exists = App::GetGameContext()->GetActorManager()->FindFreeForce(freebeam.fbx_freeforce_primary, itor);
        ROR_ASSERT(exists);
        if (!exists)
        {
            continue;
        }
        FreeForce& freeforce = *itor;
        
        // Sanity checks - base actor
        ROR_ASSERT(freeforce.ffc_base_actor);
        ROR_ASSERT(freeforce.ffc_base_actor->ar_state != ActorState::DISPOSED);
        GfxActor* gfx_actor_base = freeforce.ffc_base_actor->GetGfxActor();
        ROR_ASSERT(gfx_actor_base);
        ROR_ASSERT(freeforce.ffc_base_node != NODENUM_INVALID);
        ROR_ASSERT(freeforce.ffc_base_node < freeforce.ffc_base_actor->ar_num_nodes);

        // Sanity checks - target actor
        ROR_ASSERT(freeforce.ffc_target_actor);
        ROR_ASSERT(freeforce.ffc_target_actor->ar_state != ActorState::DISPOSED);
        GfxActor* gfx_actor_target = freeforce.ffc_target_actor->GetGfxActor();
        ROR_ASSERT(gfx_actor_target);
        ROR_ASSERT(freeforce.ffc_target_node != NODENUM_INVALID);
        ROR_ASSERT(freeforce.ffc_target_node < freeforce.ffc_target_actor->ar_num_nodes);

        // Get node positions
        Ogre::Vector3 basenode_pos = gfx_actor_base->GetSimNodeBuffer()[freeforce.ffc_base_node].AbsPosition;
        Ogre::Vector3 targetnode_pos = gfx_actor_target->GetSimNodeBuffer()[freeforce.ffc_target_node].AbsPosition;

        // Do the transforms
        freebeam.fbx_scenenode->setPosition(basenode_pos.midPoint(targetnode_pos));
        freebeam.fbx_scenenode->setOrientation(GfxScene::SpecialGetRotationTo(Ogre::Vector3::UNIT_Y, (basenode_pos - targetnode_pos)));
        freebeam.fbx_scenenode->setScale(freebeam.fbx_diameter, basenode_pos.distance(targetnode_pos), freebeam.fbx_diameter);
    }
}

void GfxScene::OnFreeForceRemoved(FreeForceID_t id)
{
    auto itor_secondary = std::find_if(m_gfx_freebeams.begin(), m_gfx_freebeams.end(),
        [id](const FreeBeamGfx& obj) { return obj.fbx_freeforce_secondary == id; });
    if (itor_secondary != m_gfx_freebeams.end())
    {
        // Just clear the freeforce ID
        itor_secondary->fbx_freeforce_secondary = FREEFORCEID_INVALID;
    }
    else
    {
        auto itor_primary = std::find_if(m_gfx_freebeams.begin(), m_gfx_freebeams.end(),
            [id](const FreeBeamGfx& obj) { return obj.fbx_freeforce_primary == id; });
        if (itor_primary != m_gfx_freebeams.end())
        {
            // Remove the whole freebeam
            this->RemoveFreeBeamGfx(itor_primary->fbx_id);
        }
    }
}

void GfxScene::OnFreeForceBroken(FreeForceID_t id)
{
    auto itor = std::find_if(m_gfx_freebeams.begin(), m_gfx_freebeams.end(),
        [id](const FreeBeamGfx& obj) { return obj.fbx_freeforce_primary == id || obj.fbx_freeforce_secondary == id; });
    if (itor != m_gfx_freebeams.end())
    {
        // Remove the whole freebeam if either freeforce broke
        this->RemoveFreeBeamGfx(itor->fbx_id);
    }
}

Ogre::Quaternion RoR::GfxScene::SpecialGetRotationTo(const Ogre::Vector3& src, const Ogre::Vector3& dest)
{
    // Based on Stan Melax's article in Game Programming Gems
    Ogre::Quaternion q;
    // Copy, since cannot modify local
    Ogre::Vector3 v0 = src;
    Ogre::Vector3 v1 = dest;
    v0.normalise();
    v1.normalise();

    // NB if the crossProduct approaches zero, we get unstable because ANY axis will do
    // when v0 == -v1
    Ogre::Real d = v0.dotProduct(v1);
    // If dot == 1, vectors are the same
    if (d >= 1.0f)
    {
        return Ogre::Quaternion::IDENTITY;
    }
    if (d < (1e-6f - 1.0f))
    {
        // Generate an axis
        Ogre::Vector3 axis = Ogre::Vector3::UNIT_X.crossProduct(src);
        if (axis.isZeroLength()) // pick another if colinear
            axis = Ogre::Vector3::UNIT_Y.crossProduct(src);
        axis.normalise();
        q.FromAngleAxis(Ogre::Radian(Ogre::Math::PI), axis);
    }
    else
    {
        Ogre::Real s = fast_sqrt((1 + d) * 2);
        if (s == 0)
            return Ogre::Quaternion::IDENTITY;

        Ogre::Vector3 c = v0.crossProduct(v1);
        Ogre::Real invs = 1 / s;

        q.x = c.x * invs;
        q.y = c.y * invs;
        q.z = c.z * invs;
        q.w = s * 0.5;
    }
    return q;
}
