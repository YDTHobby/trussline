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

#include "ShadowManager.h"

#include "Actor.h"
#include "AppContext.h"
#include "CameraManager.h"
#include "GameContext.h"
#include "GfxScene.h"

#include <algorithm>
#include <Ogre.h>
#include <Terrain/OgreTerrain.h>
#include <Overlay/OgreOverlayManager.h>
#include <Overlay/OgreOverlayContainer.h>
#include <Overlay/OgreOverlay.h>
#include <OgreMaterialManager.h>
#include <RTShaderSystem/OgreRTShaderSystem.h>

using namespace Ogre;
using namespace RoR;

ShadowManager::ShadowManager()
{
    PSSM_Shadows.mPSSMSetup.reset();
    PSSM_Shadows.mDepthShadows = false;
    // ROADMAP 6.2 caps mobile at 1-2 cascades: each split is a full extra
    // shadow render *and* another render-target switch, which is the expensive
    // part on a tiler. Desktop keeps upstream's three.
#ifdef __ANDROID__
    PSSM_Shadows.ShadowsTextureNum = 2;
#else
    PSSM_Shadows.ShadowsTextureNum = 3;
#endif
    // `gfx_shadow_cascades` overrides the platform default (0 keeps it). This
    // is the shadow-cost lever that actually works on Android: V-160 measured
    // the full 2-cascade PCF 2x2 pipeline at ~19 ms/frame on the reference
    // device while `gfx_shadow_quality` does nothing there (every split clamps
    // to ANDROID_MAX_SHADOW_TEX anyway). One cascade halves both the caster
    // pass and the receiver sampling loop - the MEDIUM preset rung.
    const int cascade_override = App::gfx_shadow_cascades->getInt();
    if (cascade_override >= 1 && cascade_override <= 3)
    {
        PSSM_Shadows.ShadowsTextureNum = cascade_override;
    }
    PSSM_Shadows.Quality = RoR::App::gfx_shadow_quality->getInt(); //0 = Low quality, 1 = mid, 2 = hq, 3 = ultra
}

ShadowManager::~ShadowManager()
{
}

void ShadowManager::loadConfiguration()
{
    this->updateShadowTechnique(); // Config handled by RoR::App
}

int ShadowManager::updateShadowTechnique()
{
    float scoef = 0.5;
    App::GetGfxScene()->GetSceneManager()->setShadowColour(Ogre::ColourValue(0.563 + scoef, 0.578 + scoef, 0.625 + scoef));
    App::GetGfxScene()->GetSceneManager()->setShowDebugShadows(App::diag_shadow_debug_overlay->getBool());

    if (App::gfx_shadow_type->getEnum<GfxShadowType>() == GfxShadowType::PSSM)
    {
        processPSSM();
        if (App::GetGfxScene()->GetSceneManager()->getShowDebugShadows())
        {
            // add the overlay elements to show the shadow maps:
            // init overlay elements
            // A second terrain load in the same process must not re-create the
            // overlay/materials: the duplicate-name throw would be swallowed by
            // the terrain-load handler and freeze the loading screen (V-132).
            OverlayManager& mgr = Ogre::OverlayManager::getSingleton();
            if (mgr.getByName("DebugOverlay") != nullptr)
            {
                mgr.getByName("DebugOverlay")->show();
                return 0;
            }
            Overlay* overlay = mgr.create("DebugOverlay");

            for (int i = 0; i < PSSM_Shadows.ShadowsTextureNum; ++i)
            {
                TexturePtr tex = App::GetGfxScene()->GetSceneManager()->getShadowTexture(i);

                // Set up a debug panel to display the shadow
                MaterialPtr debugMat = MaterialManager::getSingleton().create("Ogre/DebugTexture" + StringConverter::toString(i), ResourceGroupManager::DEFAULT_RESOURCE_GROUP_NAME);
                debugMat->getTechnique(0)->getPass(0)->setLightingEnabled(false);
                TextureUnitState* t = debugMat->getTechnique(0)->getPass(0)->createTextureUnitState(tex->getName());
                t->setTextureAddressingMode(TextureUnitState::TAM_CLAMP);

                OverlayContainer* debugPanel = (OverlayContainer*)(OverlayManager::getSingleton().createOverlayElement("Panel", "Ogre/DebugTexPanel" + StringConverter::toString(i)));
                debugPanel->_setPosition(0.8, i * 0.25);
                debugPanel->_setDimensions(0.2, 0.24);
                debugPanel->setMaterialName(debugMat->getName());
                debugPanel->setEnabled(true);
                overlay->add2D(debugPanel);
                overlay->show();
            }
        }
    }
    else
    {
        this->disableShadows();
    }
    return 0;
}

void ShadowManager::disableShadows()
{
    // Without this, shadows are a one-way door. `setShadowTechnique` used to be
    // called only from `processPSSM`, so selecting "no shadows" set nothing at
    // all: the SceneManager kept the technique from before, `GfxScene::ClearScene`
    // does not reset it either, and the caster pass survived every terrain
    // reload. A player dropping HIGH -> LOW to recover frame rate kept paying
    // the ~19 ms (V-160) until they restarted the app, which is exactly the
    // opposite of what they asked for. It escaped notice because every device
    // measurement in this project relaunches the process.
    Ogre::SceneManager* scene = App::GetGfxScene()->GetSceneManager();
    scene->setShadowTechnique(Ogre::SHADOWTYPE_NONE);
    scene->setShadowTextureCount(0);

    if (Ogre::OverlayManager::getSingletonPtr() != nullptr)
    {
        if (Ogre::Overlay* overlay = Ogre::OverlayManager::getSingleton().getByName("DebugOverlay"))
        {
            overlay->hide();
        }
    }

    // The receiver term lives in the RTSS scheme, not in the SceneManager, so
    // dropping the technique alone would leave every generated material still
    // sampling a shadow map that is no longer rendered.
    Ogre::RTShader::ShaderGenerator* shaderGenerator = App::GetGfxScene()->GetShaderGenerator();
    if (shaderGenerator != nullptr)
    {
        Ogre::RTShader::RenderState* schemeState = shaderGenerator->getRenderState(Ogre::MSN_SHADERGEN);
        if (Ogre::RTShader::SubRenderState* oldState =
                schemeState->getSubRenderState(Ogre::RTShader::SRS_SHADOW_MAPPING))
        {
            schemeState->removeSubRenderState(oldState);
        }
        shaderGenerator->invalidateScheme(Ogre::MSN_SHADERGEN);
    }

    RoR::LogFormat("[RoR|Gfx] shadows disabled (technique cleared, RTSS receiver removed)");
}

void ShadowManager::processPSSM()
{
    App::GetGfxScene()->GetSceneManager()->setShadowTechnique(Ogre::SHADOWTYPE_TEXTURE_ADDITIVE_INTEGRATED);

    App::GetGfxScene()->GetSceneManager()->setShadowDirectionalLightExtrusionDistance(299.0f);
    // One cascade gets a shorter range on purpose: a single 1024 map stretched
    // over 350 m is ~3 m per texel, and the first device run of the MEDIUM rung
    // rendered exactly what that predicts - a speckled, acne-ridden blob. At
    // 160 m the same map is dense enough to read as a shadow, casters beyond
    // the range drop out of the caster pass, and "shadows near you" is the
    // honest description of what a mid-tier phone is buying.
    App::GetGfxScene()->GetSceneManager()->setShadowFarDistance(
        PSSM_Shadows.ShadowsTextureNum == 1 ? 160.0f : 350.0f);
    App::GetGfxScene()->GetSceneManager()->setShadowTextureCountPerLightType(Ogre::Light::LT_DIRECTIONAL, PSSM_Shadows.ShadowsTextureNum);
    App::GetGfxScene()->GetSceneManager()->setShadowTextureCount(PSSM_Shadows.ShadowsTextureNum);

    App::GetGfxScene()->GetSceneManager()->setShadowTextureSelfShadow(true);
    App::GetGfxScene()->GetSceneManager()->setShadowCasterRenderBackFaces(true);

    // The material is a depth-only RTSS pass. OGRE 14 generates the matching
    // backend shader (GLSLang/SPIR-V on Android), so no Cg caster is involved.
    MaterialPtr shadowMat = MaterialManager::getSingleton().getByName("Ogre/shadow/depth/caster");
    App::GetGfxScene()->GetSceneManager()->setShadowTextureCasterMaterial(shadowMat);

    // ROADMAP 6.2: shadow-map resolution is tuned per tier, and only as many
    // configs are set as there are shadow textures. The old code always wrote
    // three configs regardless of `ShadowsTextureNum`, which left a stale third
    // entry once mobile dropped to two cascades.
    //
    // The Android caps are not cosmetic. V-75 measured a single 4096x4096 RTT
    // driving GL memory to ~2 GB on this 3.8 GB device and taking the system
    // down with it; a 3072 + 2048 + 2048 shadow set is the same mistake in a
    // different subsystem. 1024/512 is what the entry tier can actually afford.
    int split_sizes[3];
    if (PSSM_Shadows.Quality == 3)
    {
        split_sizes[0] = 4096; split_sizes[1] = 3072; split_sizes[2] = 2048;
        PSSM_Shadows.lambda = 0.965f;
    }
    else if (PSSM_Shadows.Quality == 2)
    {
        split_sizes[0] = 3072; split_sizes[1] = 2048; split_sizes[2] = 2048;
        PSSM_Shadows.lambda = 0.97f;
    }
    else if (PSSM_Shadows.Quality == 1)
    {
        split_sizes[0] = 2048; split_sizes[1] = 1024; split_sizes[2] = 1024;
        PSSM_Shadows.lambda = 0.975f;
    }
    else
    {
        split_sizes[0] = 1024; split_sizes[1] = 1024; split_sizes[2] = 512;
        PSSM_Shadows.lambda = 0.98f;
    }

    // NOTE for whoever resumes: lambda 0.97-0.98 is tuned for three or more
    // cascades, and with the two this tier uses it collapses cascade 0 to
    // roughly the first nine metres - closer than the chase camera sits. That
    // looked like the cause of the missing near-field shadows, but weighting
    // toward uniform (0.60) was tried and measured on device and changed
    // nothing, so it is deliberately NOT applied. Recorded so the next session
    // does not spend the same experiment twice.

#ifdef __ANDROID__
    const int ANDROID_MAX_SHADOW_TEX = 1024;
    for (int i = 0; i < 3; ++i)
    {
        split_sizes[i] = std::min(split_sizes[i], ANDROID_MAX_SHADOW_TEX);
    }
#endif

    for (int i = 0; i < PSSM_Shadows.ShadowsTextureNum && i < 3; ++i)
    {
        App::GetGfxScene()->GetSceneManager()->setShadowTextureConfig(
            static_cast<size_t>(i), split_sizes[i], split_sizes[i], PF_DEPTH16);
    }

    // OGRE creates the shadow-texture viewports with the DEFAULT material
    // scheme. Vulkan has no fixed-function path, so under that scheme neither
    // the scene's fixed-function materials nor the depth caster resolve to a
    // renderable technique, and every map stays at clear depth — shadows
    // initialise but never darken anything. Route the caster render through
    // the same RTSS scheme as the main viewport.
    for (int i = 0; i < PSSM_Shadows.ShadowsTextureNum; ++i)
    {
        Ogre::TexturePtr shadow_tex = App::GetGfxScene()->GetSceneManager()->getShadowTexture(i);
        shadow_tex->getBuffer()->getRenderTarget()->getViewport(0)->setMaterialScheme(Ogre::MSN_SHADERGEN);
    }

    if (!PSSM_Shadows.mPSSMSetup)
    {
        if (PSSM_Shadows.ShadowsTextureNum == 1)
        {
            // The MEDIUM-preset rung (V-161): one shadow map, one caster pass.
            // `PSSMShadowCameraSetup::calculateSplitPoints` throws on fewer than
            // 2 splits - found the hard way, the exception parking terrain load
            // at 14% exactly like V-132 - so a single cascade uses OGRE's
            // focused setup instead, which exists for precisely this shape. The
            // RTSS receiver still wants a split list; a synthetic {near, far}
            // pair makes its one cascade cover the whole shadow range, and
            // `IntegratedPSSM3` takes its single-texture branch.
            Ogre::FocusedShadowCameraSetup* focusedSetup = new Ogre::FocusedShadowCameraSetup();
            PSSM_Shadows.mPSSMSetup.bind(focusedSetup);

            Ogre::PSSMShadowCameraSetup::SplitPointList single_split;
            single_split.push_back(App::GetCameraManager()->GetCamera()->getNearClipDistance());
            single_split.push_back(App::GetGfxScene()->GetSceneManager()->getShadowFarDistance());
            configureRTSSPSSM(single_split);
        }
        else
        {
        // shadow camera setup
        Ogre::PSSMShadowCameraSetup* pssmSetup = new Ogre::PSSMShadowCameraSetup();

        // Must match `ShadowsTextureNum`, or OGRE splits the range for more
        // cascades than there are shadow textures to hold them.
        pssmSetup->calculateSplitPoints(PSSM_Shadows.ShadowsTextureNum, App::GetCameraManager()->GetCamera()->getNearClipDistance(), App::GetGfxScene()->GetSceneManager()->getShadowFarDistance(), PSSM_Shadows.lambda);
        pssmSetup->setSplitPadding(App::GetCameraManager()->GetCamera()->getNearClipDistance());

        // One factor per split: OGRE throws InvalidParametersException for an
        // index at or past the count given to calculateSplitPoints, and that
        // exception aborts the entire terrain load at 14%.
        for (int i = 0; i < PSSM_Shadows.ShadowsTextureNum; ++i)
        {
            pssmSetup->setOptimalAdjustFactor(static_cast<size_t>(i), -1);
        }

        PSSM_Shadows.mPSSMSetup.bind(pssmSetup);

        configureRTSSPSSM(pssmSetup->getSplitPoints());
        }
    }
    App::GetGfxScene()->GetSceneManager()->setShadowCameraSetup(PSSM_Shadows.mPSSMSetup);
}

void ShadowManager::updatePSSM()
{
    if (!PSSM_Shadows.mPSSMSetup.get())
        return;
    //Ugh what here?
}

void ShadowManager::logCascadeDiagnostics()
{
    if (!PSSM_Shadows.mPSSMSetup.get())
        return;

    if (PSSM_Shadows.ShadowsTextureNum == 1)
        return; // Single-map rung binds FocusedShadowCameraSetup; the cast below would be UB.

    Ogre::SceneManager* scene_mgr = App::GetGfxScene()->GetSceneManager();
    Ogre::Camera* cam = App::GetCameraManager()->GetCamera();
    const Ogre::PSSMShadowCameraSetup* pssm =
        static_cast<const Ogre::PSSMShadowCameraSetup*>(PSSM_Shadows.mPSSMSetup.get());
    const Ogre::PSSMShadowCameraSetup::SplitPointList& splits = pssm->getSplitPoints();

    // `IntegratedPSSM3::updateGpuProgramsParams` uploads the split points already
    // projected, and the receiver compares them against `gl_FragCoord.z`. Repeat
    // that transform here so the log can be read against a fragment depth without
    // a debugger attached; a split range in metres alone cannot be compared to
    // anything the shader sees.
    const Ogre::Matrix4& proj = cam->getProjectionMatrixWithRSDepth();
    const Ogre::Matrix4& view = cam->getViewMatrix();

    for (int i = 0; i < PSSM_Shadows.ShadowsTextureNum && (size_t)(i + 1) < splits.size(); ++i)
    {
        Ogre::TexturePtr tex = scene_mgr->getShadowTexture(static_cast<size_t>(i));
        if (!tex)
            continue;
        Ogre::RenderTarget* rt = tex->getBuffer()->getRenderTarget();
        const Ogre::RenderTarget::FrameStats& stats = rt->getStatistics();

        const Ogre::Vector4 clip = proj * Ogre::Vector4(0.f, 0.f, -splits[i + 1], 1.f);

        // The render-target name is logged because two cascades reporting
        // identical counts is ambiguous between "the same lone caster sits in
        // both volumes" and "both reads alias one target". The viewport mask is
        // logged because OGRE recomputes it from the light mask every frame, so
        // it is the value that actually decides what casts (see the note on
        // GfxScene::TERRAIN_MAIN_LIGHT_MASK).
        RoR::LogFormat(
            "[RoR|Gfx] cascade %d: %.2f..%.2f m (proj far %.6f), map %ux%u '%s', vis mask 0x%08x, caster pass drew %u tris / %u batches",
            i, splits[i], splits[i + 1], clip.z / clip.w,
            static_cast<unsigned>(tex->getWidth()), static_cast<unsigned>(tex->getHeight()),
            rt->getName().c_str(),
            static_cast<unsigned>(rt->getViewport(0)->getVisibilityMask()),
            static_cast<unsigned>(stats.triangleCount), static_cast<unsigned>(stats.batchCount));
    }

    // Which cascade the vehicle actually lands in. The receiver picks by depth,
    // so knowing the truck sits at N metres is only half the answer - the other
    // half is what that becomes after projection.
    const ActorPtr& player = App::GetGameContext()->GetPlayerActor();
    if (player)
    {
        const SimVec3 pos = player->getPosition();
        const Ogre::Vector4 view_pos = view * Ogre::Vector4(pos.x, pos.y, pos.z, 1.f);
        const Ogre::Vector4 clip_pos = proj * view_pos;
        RoR::LogFormat("[RoR|Gfx] player actor at %.2f m from camera, proj depth %.6f (camera near %.3f far %.1f, shadow far %.1f)",
            -view_pos.z, clip_pos.z / clip_pos.w,
            cam->getNearClipDistance(), cam->getFarClipDistance(),
            scene_mgr->getShadowFarDistance());
    }

    // The caster pass drawing far less than the main pass is the signature of an
    // exclusion, not of an empty scene, so log the main viewport for scale. The
    // visibility mask matters because OGRE derives the shadow viewport's mask
    // from `light->getLightMask() & viewport->getVisibilityMask()`
    // (OgreTextureShadowRenderer.cpp), and this fork gives the sun a dedicated
    // mask bit - so a mismatch there silently empties the caster pass.
    Ogre::Viewport* main_vp = App::GetAppContext()->GetViewport();
    size_t casters = 0, non_casters = 0, invisible = 0;
    for (const auto& entry : scene_mgr->getMovableObjects(Ogre::MOT_ENTITY))
    {
        Ogre::MovableObject* mo = entry.second;
        if (!mo->getVisible())       { ++invisible; }
        else if (mo->getCastShadows()) { ++casters; }
        else                         { ++non_casters; }
    }
    RoR::LogFormat("[RoR|Gfx] main viewport drew %u tris / %u batches, visibility mask 0x%08x; entities: %u casting, %u not casting, %u hidden",
        static_cast<unsigned>(main_vp->_getNumRenderedFaces()),
        static_cast<unsigned>(main_vp->_getNumRenderedBatches()),
        static_cast<unsigned>(main_vp->getVisibilityMask()),
        static_cast<unsigned>(casters), static_cast<unsigned>(non_casters),
        static_cast<unsigned>(invisible));

    // Once only: the caster-pass triangle count has to be matched against a
    // specific object to mean anything. Names plus per-entity triangle counts
    // make that a lookup instead of a guess.
    static bool s_logged_caster_inventory = false;
    if (!s_logged_caster_inventory)
    {
        s_logged_caster_inventory = true;
        for (const auto& entry : scene_mgr->getMovableObjects(Ogre::MOT_ENTITY))
        {
            Ogre::Entity* ent = static_cast<Ogre::Entity*>(entry.second);
            if (!ent->getVisible() || !ent->getCastShadows())
                continue;
            size_t tris = 0;
            if (ent->getMesh())
            {
                for (Ogre::SubMesh* sub : ent->getMesh()->getSubMeshes())
                {
                    tris += sub->indexData->indexCount / 3;
                }
            }
            RoR::LogFormat("[RoR|Gfx]   caster '%s': %u tris, visibility flags 0x%08x, %u subentities",
                ent->getName().c_str(), static_cast<unsigned>(tris),
                static_cast<unsigned>(ent->getVisibilityFlags()),
                static_cast<unsigned>(ent->getNumSubEntities()));
        }
    }
}

void ShadowManager::updateTerrainMaterial(Ogre::TerrainMaterialGeneratorA::SM2Profile* matProfile)
{
    if (App::gfx_shadow_type->getEnum<GfxShadowType>() == GfxShadowType::PSSM)
    {
        // On the single-map rung the bound setup is FocusedShadowCameraSetup,
        // so the PSSM cast would be UB; a null PSSM pointer is the documented
        // "one shadow map" mode of SM2Profile.
        Ogre::PSSMShadowCameraSetup* pssmSetup = (PSSM_Shadows.ShadowsTextureNum == 1)
            ? nullptr
            : static_cast<Ogre::PSSMShadowCameraSetup*>(PSSM_Shadows.mPSSMSetup.get());
        // setReceiveDynamicShadowsDepth was fork-only; stock SM2Profile has no such knob.
        matProfile->setReceiveDynamicShadowsLowLod(false);
        matProfile->setReceiveDynamicShadowsEnabled(true);
        matProfile->setReceiveDynamicShadowsPSSM(pssmSetup);
        matProfile->setLightmapEnabled(false);
    }
}

void ShadowManager::configureRTSSPSSM(const Ogre::PSSMShadowCameraSetup::SplitPointList& splitPointList)
{
    Ogre::RTShader::ShaderGenerator* shaderGenerator = App::GetGfxScene()->GetShaderGenerator();
    if (shaderGenerator == nullptr)
    {
        OGRE_EXCEPT(Ogre::Exception::ERR_INVALID_STATE,
            "PSSM shadows require an initialized RTShader System", "ShadowManager::configureRTSSPSSM");
    }

    // Non-fixed-function renderers select this scheme automatically. Select it
    // explicitly on desktop as well so the same generated receiver shaders are
    // exercised there instead of silently falling back to the legacy pipeline.
    App::GetAppContext()->GetViewport()->setMaterialScheme(Ogre::MSN_SHADERGEN);

    Ogre::RTShader::RenderState* schemeState = shaderGenerator->getRenderState(Ogre::MSN_SHADERGEN);

    // Belt and braces: `GfxScene::InitShaderGenerator` already declares this,
    // and the reasoning lives there because Cook-Torrance lighting depends on it
    // too. Repeated here because `IntegratedPSSM3::preAddToRenderState` drops
    // the shadow term outright at count zero, and PSSM setup can run before or
    // after other scheme edits depending on load order.
    schemeState->setLightCount(1);
    if (Ogre::RTShader::SubRenderState* oldState =
            schemeState->getSubRenderState(Ogre::RTShader::SRS_SHADOW_MAPPING))
    {
        schemeState->removeSubRenderState(oldState);
    }

    Ogre::RTShader::SubRenderState* pssmState =
        shaderGenerator->createSubRenderState(Ogre::RTShader::SRS_SHADOW_MAPPING);
    pssmState->setParameter("split_points", splitPointList);
    pssmState->setParameter("filter", "pcf4");
    if (App::diag_shadow_debug_pssm->getBool())
    {
        // Compiles DEBUG_PSSM into the receiver shader, which tints each
        // cascade red/green/blue. It answers the one question a screenshot
        // cannot: whether the receiver runs at all. A tinted scene means the
        // sub-render state attached and cascades select, so any missing
        // darkening is the depth comparison; an untinted scene means
        // IntegratedPSSM3::preAddToRenderState refused the pass and no shadow
        // term was ever compiled in.
        pssmState->setParameter("debug", "true");
    }
    schemeState->addTemplateSubRenderState(pssmState);

    // IntegratedPSSM3::preAddToRenderState drops itself when the scheme's light
    // count is zero, and RTSS only raises that count when it first *sees* a
    // light. Shadows are configured at terrain-load 14%, while the sun is not
    // created until the sky/light subsystems at 25-27%, so at this point the
    // count is genuinely 0. Log it rather than assume the later invalidate
    // rescues it.
    RoR::LogFormat("[RoR|Gfx] RTSS scheme light count at PSSM setup: %d",
        static_cast<int>(schemeState->getLightCount()));

    // Managed materials are parsed before GfxScene initializes RTSS, so an
    // rtshader_system block in shadows_depth.material cannot be translated at
    // that point. Configure OGRE's sample depth-only caster state here instead.
    // Despite the historical SRS_GBUFFER name, this is one depth output for a
    // shadow map, not a deferred renderer or a multi-target G-buffer.
    Ogre::MaterialPtr casterMaterial = Ogre::MaterialManager::getSingleton().getByName(
        "Ogre/shadow/depth/caster");
    casterMaterial->load();
    shaderGenerator->createShaderBasedTechnique(
        *casterMaterial, Ogre::MSN_DEFAULT, Ogre::MSN_SHADERGEN);
    Ogre::RTShader::RenderState* casterState = shaderGenerator->getRenderState(
        Ogre::MSN_SHADERGEN, *casterMaterial, 0);
    if (Ogre::RTShader::SubRenderState* oldDepthState =
            casterState->getSubRenderState(Ogre::RTShader::SRS_GBUFFER))
    {
        casterState->removeSubRenderState(oldDepthState);
    }
    Ogre::RTShader::SubRenderState* depthState =
        shaderGenerator->createSubRenderState(Ogre::RTShader::SRS_GBUFFER);
    depthState->setParameter("target_buffers", Ogre::StringVector{"depth"});
    casterState->addTemplateSubRenderState(depthState);

    shaderGenerator->invalidateScheme(Ogre::MSN_SHADERGEN);

    RoR::LogFormat("[RoR|Gfx] RTSS PSSM enabled (%u splits, PCF 2x2)",
        static_cast<unsigned>(splitPointList.size() - 1));
}
