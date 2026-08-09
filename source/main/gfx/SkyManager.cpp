/*
    This source file is part of Trussline

    Trussline is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.
*/

#include "SkyManager.h"

#include "AppContext.h"
#include "CameraManager.h"
#include "GfxScene.h"
#include "Terrain.h"

#include <OgreCamera.h>
#include <OgreEntity.h>
#include <OgreLight.h>
#include <OgreMaterialManager.h>
#include <OgreMeshManager.h>
#include <OgreSceneManager.h>
#include <OgreSceneNode.h>
#include <OgreTechnique.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace Ogre;

namespace RoR {

namespace {

const char* SKY_MATERIAL = "Trussline/Sky";
const char* SKY_MESH     = "Trussline/SkyDome";
const Real  DOME_RADIUS  = 1000.f; //!< Arbitrary: the vertex stage pins it to the far plane.

/// Palette keyframes across a day. Kept small and hand-tuned rather than
/// physically derived - a full scattering integral is what Caelum and SkyX did,
/// and it is exactly the cost this replacement exists to avoid.
struct SkyKeyframe
{
    float        sun_height;   //!< sin(elevation), -1..1
    ColourValue  zenith;
    ColourValue  horizon;
    ColourValue  sun;
};

const SkyKeyframe SKY_KEYS[] = {
    { -0.40f, ColourValue(0.015f, 0.020f, 0.055f), ColourValue(0.030f, 0.035f, 0.070f), ColourValue(0.10f, 0.11f, 0.20f) }, // night
    { -0.10f, ColourValue(0.060f, 0.080f, 0.180f), ColourValue(0.240f, 0.170f, 0.190f), ColourValue(0.55f, 0.32f, 0.22f) }, // civil twilight
    {  0.05f, ColourValue(0.140f, 0.230f, 0.450f), ColourValue(0.900f, 0.520f, 0.310f), ColourValue(1.00f, 0.55f, 0.30f) }, // sunrise/sunset
    {  0.30f, ColourValue(0.170f, 0.330f, 0.680f), ColourValue(0.780f, 0.760f, 0.720f), ColourValue(1.00f, 0.86f, 0.68f) }, // morning/evening
    {  1.00f, ColourValue(0.180f, 0.360f, 0.720f), ColourValue(0.720f, 0.800f, 0.900f), ColourValue(1.00f, 0.97f, 0.90f) }, // midday
};
const int SKY_KEY_COUNT = sizeof(SKY_KEYS) / sizeof(SKY_KEYS[0]);

ColourValue LerpColour(const ColourValue& a, const ColourValue& b, float t)
{
    return ColourValue(
        a.r + (b.r - a.r) * t,
        a.g + (b.g - a.g) * t,
        a.b + (b.b - a.b) * t,
        1.f);
}

void SamplePalette(float sun_height, ColourValue& zenith, ColourValue& horizon, ColourValue& sun)
{
    if (sun_height <= SKY_KEYS[0].sun_height)
    {
        zenith = SKY_KEYS[0].zenith; horizon = SKY_KEYS[0].horizon; sun = SKY_KEYS[0].sun;
        return;
    }
    for (int i = 1; i < SKY_KEY_COUNT; ++i)
    {
        if (sun_height <= SKY_KEYS[i].sun_height)
        {
            const SkyKeyframe& lo = SKY_KEYS[i - 1];
            const SkyKeyframe& hi = SKY_KEYS[i];
            const float span = hi.sun_height - lo.sun_height;
            const float t = span > 1e-5f ? (sun_height - lo.sun_height) / span : 0.f;
            zenith  = LerpColour(lo.zenith,  hi.zenith,  t);
            horizon = LerpColour(lo.horizon, hi.horizon, t);
            sun     = LerpColour(lo.sun,     hi.sun,     t);
            return;
        }
    }
    const SkyKeyframe& last = SKY_KEYS[SKY_KEY_COUNT - 1];
    zenith = last.zenith; horizon = last.horizon; sun = last.sun;
}

} // namespace

SkyManager::SkyManager()
{
    this->CreateDome();
    this->UpdateSunAndColours();
}

SkyManager::~SkyManager()
{
    SceneManager* scene = App::GetGfxScene()->GetSceneManager();
    if (scene == nullptr)
        return;

    if (m_sun_light != nullptr)
    {
        scene->destroyLight(m_sun_light);
        m_sun_light = nullptr;
    }
    if (m_dome_entity != nullptr)
    {
        scene->destroyEntity(m_dome_entity);
        m_dome_entity = nullptr;
    }
    if (m_dome_node != nullptr)
    {
        scene->destroySceneNode(m_dome_node);
        m_dome_node = nullptr;
    }
}

void SkyManager::CreateDome()
{
    SceneManager* scene = App::GetGfxScene()->GetSceneManager();

    m_material = MaterialManager::getSingleton().getByName(SKY_MATERIAL);
    if (!m_material)
    {
        LOG("[RoR|Sky] material '" + String(SKY_MATERIAL) + "' not found; sky disabled");
        return;
    }
    m_material->load();

    // OGRE's prefab sphere is enough: all shading is per-fragment from the view
    // direction, so the mesh only has to enclose the camera. Its radius is
    // irrelevant because the vertex stage pins the dome to the far plane and
    // normalises the direction per fragment.
    m_dome_entity = scene->createEntity("Trussline_SkyDome", SceneManager::PT_SPHERE);
    m_dome_entity->setMaterial(m_material);
    m_dome_entity->setCastShadows(false);
    // Excluded from the terrain sun's mask so it never interacts with the
    // one-light terrain pass fixed in V-123. Draw order is a CVar - see
    // ApplyDrawOrder().
    m_dome_entity->setLightMask(0);
    this->ApplyDrawOrder();

    m_dome_node = scene->getRootSceneNode()->createChildSceneNode();
    m_dome_node->attachObject(m_dome_entity);

    m_sun_light = scene->createLight("Trussline_SkySun");
    m_sun_light->setType(Light::LT_DIRECTIONAL);
    m_sun_light->setCastShadows(true);
}

void SkyManager::ApplyDrawOrder()
{
    const bool late = App::gfx_sky_late->getBool();
    if (m_draw_order_applied == static_cast<int>(late))
        return;
    m_draw_order_applied = static_cast<int>(late);

    // Late: the dome is drawn after the opaque pass and depth-tested, so the
    // fragments the terrain and vehicles cover are rejected before the sky's
    // shader runs. That shader is not cheap - two gradients, a scattering lobe,
    // a sun disc and two octaves of value noise, all of it evaluated for every
    // pixel of the screen when the sky goes first with the depth test off.
    //
    // The vertex stage already pins the dome to the far plane (z = w), so with a
    // standard (non-reversed) depth buffer cleared to 1.0 the test is
    // less-equal: it passes exactly where nothing opaque was drawn.
    //
    // Culling stays off deliberately. The dome is centred on the camera, so
    // every view ray crosses the sphere exactly once and there is no second
    // layer to remove; and what the camera sees from the centre is the sphere's
    // *inside*, so enabling back-face culling would delete the sky outright.
    //
    // Early is the old unconditional behaviour, kept as the A/B side and as the
    // rollback if a transparent that draws before the sky (flares, glass, the
    // water horizon) shows through against it.
    if (m_dome_entity != nullptr)
    {
        m_dome_entity->setRenderQueueGroup(
            late ? Ogre::RENDER_QUEUE_SKIES_LATE : Ogre::RENDER_QUEUE_SKIES_EARLY);
    }
    if (m_material && m_material->getNumTechniques() > 0
        && m_material->getTechnique(0)->getNumPasses() > 0)
    {
        Pass* pass = m_material->getTechnique(0)->getPass(0);
        pass->setDepthCheckEnabled(late);
        pass->setDepthFunction(Ogre::CMPF_LESS_EQUAL);
    }

    RoR::LogFormat("[RoR|Sky] draw order: %s", late ? "late (depth-tested)" : "early (unconditional)");
}

void SkyManager::SetTime(double time)
{
    // Accept either a 0..1 fraction or a Caelum-style Julian day; only the
    // fractional part is meaningful to this sky.
    m_day_fraction = time - std::floor(time);
}

std::string SkyManager::GetPrettyTime() const
{
    const int total_seconds = static_cast<int>(m_day_fraction * 24.0 * 3600.0) % 86400;
    const int h = total_seconds / 3600;
    const int m = (total_seconds % 3600) / 60;
    const int s = total_seconds % 60;

    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d", h, m, s);
    return std::string(buf);
}

void SkyManager::UpdateSunAndColours()
{
    if (!m_material || m_sun_light == nullptr)
        return;

    // Sun rides a simple arc: noon overhead, midnight below. Good enough for a
    // driving sim, and it keeps the shadow direction plausible all day.
    const Real angle = static_cast<Real>((m_day_fraction - 0.25) * Math::TWO_PI);
    Vector3 sun_dir(std::cos(angle) * 0.35f, std::sin(angle), std::cos(angle) * 0.94f);
    sun_dir.normalise();

    const float sun_height = static_cast<float>(sun_dir.y);

    ColourValue zenith, horizon, sun;
    SamplePalette(sun_height, zenith, horizon, sun);

    // The light points *from* the sun toward the scene.
    m_sun_light->setDirection(-sun_dir);
    const float day = std::max(0.f, std::min(1.f, (sun_height + 0.1f) / 0.35f));
    m_sun_light->setDiffuseColour(sun * day);
    m_sun_light->setSpecularColour(sun * day);
    m_sun_light->setVisible(day > 0.01f);

    Pass* pass = m_material->getTechnique(0)->getPass(0);
    GpuProgramParametersSharedPtr params = pass->getFragmentProgramParameters();
    if (params)
    {
        // A named constant the compiled program does not have makes
        // `setNamedConstant` throw, and this runs inside the terrain-load
        // handler - so one stale shader in a resource pack takes the whole load
        // down with an exception whose message never mentions the sky. That is
        // exactly how the first attempt at the tonemapped sky failed: the source
        // was edited but the packaged `materials.zip` was not re-staged, and the
        // symptom was "terrain will not load". Missing uniforms are a content
        // mismatch, not a fatal condition.
        params->setIgnoreMissingParams(true);

        params->setNamedConstant("skyZenithColour", Vector4(zenith.r, zenith.g, zenith.b, 1.f));
        params->setNamedConstant("skyHorizonColour", Vector4(horizon.r, horizon.g, horizon.b, 1.f));
        params->setNamedConstant("sunDirection", Vector4(sun_dir.x, sun_dir.y, sun_dir.z, 0.f));
        // Disc intensity drops at night so the sun does not punch through the
        // dark palette on the far side of the arc.
        params->setNamedConstant("sunColour", Vector4(sun.r, sun.g, sun.b, 6.f * day));
        params->setNamedConstant("skyParams",
            Vector4(0.35f, 1.0f, m_elapsed, 0.6f));

        // Same values TonemapSRS feeds every other surface, so one frame is not
        // graded two different ways. `w` doubles as the on/off switch - the sky
        // runs its own program, so it cannot be added and removed from a render
        // state the way the SRS is.
        params->setNamedConstant("tl_tonemap_params", Vector4(
            App::gfx_tonemap_exposure->getFloat(),
            App::gfx_tonemap_grade->getFloat(),
            App::gfx_tonemap_saturation->getFloat(),
            App::gfx_tonemap->getBool() ? 1.f : 0.f));
    }

    // Ambient tracks the zenith so terrain does not stay lit at midnight.
    App::GetGfxScene()->GetSceneManager()->setAmbientLight(zenith * 0.9f);
}

void SkyManager::ApplyTerrainSettings(int fog_start, int fog_end)
{
    m_fog_start = fog_start;
    m_fog_end = fog_end;

    if (fog_start >= 0 && fog_end > fog_start)
    {
        SceneManager* scene = App::GetGfxScene()->GetSceneManager();
        ColourValue zenith, horizon, sun;
        SamplePalette(0.5f, zenith, horizon, sun);
        scene->setFog(FOG_LINEAR, horizon,
            0.f, static_cast<Real>(fog_start), static_cast<Real>(fog_end));
    }
}

bool SkyManager::UpdateSky(float dt)
{
    m_elapsed += dt;

    // Re-centre the dome on the viewer every frame. This used to happen only as
    // a side effect of the reflection-cubemap update, which returns early when
    // `gfx_envmap_enabled` is false - so with reflections off the dome stayed
    // wherever it was last put (the world origin on a fresh launch) and the sky
    // collapsed into a ball in the distance. The sky owns this invariant now.
    if (App::GetCameraManager() != nullptr)
    {
        this->NotifySkyCameraChanged(App::GetCameraManager()->GetCamera());
    }

    this->ApplyDrawOrder(); // No-op unless the CVar moved since last frame.

    if (m_time_factor != 0.f)
    {
        // `m_time_factor` is a multiplier on real time, matching the old
        // Caelum semantics the settings UI and scripts already expect.
        m_day_fraction += (dt * m_time_factor) / 86400.0;
        m_day_fraction -= std::floor(m_day_fraction);
    }

    this->UpdateSunAndColours();
    return true;
}

void SkyManager::NotifySkyCameraChanged(Camera* cam)
{
    if (m_dome_node != nullptr && cam != nullptr)
    {
        // Keep the dome centred on the viewer so it never clips or parallaxes.
        m_dome_node->setPosition(cam->getDerivedPosition());
    }
}

} // namespace RoR
