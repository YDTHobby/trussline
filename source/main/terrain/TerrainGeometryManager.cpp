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

#include "TerrainGeometryManager.h"

#include "Actor.h"
#include "Application.h"
#include "ContentManager.h"
#include "Language.h"
#include "GfxScene.h"
#include "TonemapSRS.h"
#include "GUIManager.h"
#include "GUI_LoadingWindow.h"
#include "Terrain.h"
#include "Terrn2FileFormat.h"
#include "ShadowManager.h"
// R-19 RESOLVED: RoR's vendored fork of TerrainMaterialGeneratorA is gone.
//
// The fork existed to bolt PSSM cascades onto OGRE 1.x's terrain generator, and
// generated its shaders from C++ strings with Cg and HLSL backends - its GLSL
// and GLSL-ES helpers were never implemented, which is why terrain had no
// working backend on Vulkan and why RISKS.md rated this the highest-risk item
// in the Cg work.
//
// It is unnecessary as of OGRE 13.6: the stock TerrainMaterialGeneratorA
// generates its shaders through the RTSS, so it is Cg-free and works on any
// backend RTSS supports - including Vulkan, which Spike A proved on hardware.
// Its SM2Profile also already exposes PSSM support directly.
#include <Terrain/OgreTerrainMaterialGeneratorA.h>
#include "OTCFileFormat.h"

#include <OgreLight.h>
#include <Terrain/OgreTerrainGroup.h>

using namespace Ogre;
using namespace RoR;

/// @author: http://www.ogre3d.org/forums/viewtopic.php?f=5&t=72455
///
/// Ported to OGRE 14: the Profile system this was built around is vestigial.
/// TerrainMaterialGenerator::Profile is now an empty tag struct, there is no
/// mProfiles list and no setActiveProfile(), and only generate() and
/// generateForCompositeMap() remain pure virtual. So the nested Profile is
/// flattened into the generator itself and the members it used to reach
/// through getParent() are now just its own.
class Terrn2CustomMaterial : public Ogre::TerrainMaterialGenerator
{
public:

    Terrn2CustomMaterial(Ogre::String materialName, bool addNormalmap, bool cloneMaterial) 
      : m_material_name(materialName), m_add_normal_map(addNormalmap), m_clone_material(cloneMaterial)
    {
    }

    void setMaterialByName(const Ogre::String materialName)
    {
        m_material_name = materialName;
        this->_markChanged();
    };

    bool               isVertexCompressionSupported () const override { return false; }
    void               setLightmapEnabled           (bool set) override {}
    Ogre::MaterialPtr  generate                     (const Ogre::Terrain* terrain) override;
    Ogre::uint8        getMaxLayers                 (const Ogre::Terrain* terrain) const override { return 0; };
    void               updateParams                 (const Ogre::MaterialPtr& mat, const Ogre::Terrain* terrain) override {};
    void               updateParamsForCompositeMap  (const Ogre::MaterialPtr& mat, const Ogre::Terrain* terrain) override {};

    Ogre::MaterialPtr generateForCompositeMap(const Ogre::Terrain* terrain) override
    {
        return terrain->_getCompositeMapMaterial();
    };

    void requestOptions(Ogre::Terrain* terrain) override
    {
        terrain->_setMorphRequired(false);
        terrain->_setNormalMapRequired(true); // enable global normal map
        terrain->_setLightMapRequired(false);
        terrain->_setCompositeMapRequired(false);
    };

protected:
    Ogre::String m_material_name;
    bool m_clone_material;
    bool m_add_normal_map;
};

/// Stock OGRE 14 terrain shaders intentionally budget one dynamic light. The
/// unfiltered pass used whichever nearby light sorted first, so enabling a
/// vehicle flare could replace the directional sun and darken the whole page.
/// Restrict every generated terrain pass to the sun's dedicated light-mask bit
/// while retaining the one-light shader and its measured mobile cost.
class TrusslineTerrainMaterialGenerator : public Ogre::TerrainMaterialGeneratorA
{
public:
    TrusslineTerrainMaterialGenerator()
    {
        // ROADMAP 6.4 tonemapping. The terrain never sees the MSN_SHADERGEN
        // scheme template - `TerrainMaterialGeneratorA` builds its own state
        // from a fixed SRS list, which is why a scheme-wide stage reached
        // vehicles but not the ground (V-144, and the same structure that hid
        // PSSM's debug tint in V-139).
        //
        // Add it to *this generator's* template instead. Every per-page material
        // is built with `mainRenderState->link(*tplRS, pass, pass)`, so the stage
        // is present when the state is first constructed. That matters: the
        // earlier attempt injected into the already-built per-pass state with
        // releasePrograms/acquirePrograms, which silently dropped the terrain's
        // own TerrainTransform/TerrainSurface states and flattened the ground to
        // a single colour (variance stdev 7.90 -> 0.00). Building it in from the
        // start has nothing to clobber.
        if (!App::gfx_tonemap->getBool())
            return;

        Ogre::RTShader::ShaderGenerator* sg = App::GetGfxScene()->GetShaderGenerator();
        Ogre::RTShader::RenderState* tpl = this->getMainRenderState();
        if (!sg || !tpl)
            return;

        if (Ogre::RTShader::SubRenderState* tonemap = sg->createSubRenderState(TonemapSRS::Type))
        {
            tpl->addTemplateSubRenderState(tonemap);
            RoR::LogFormat("[RoR|Gfx] tonemapping added to the terrain material template");
        }
    }

    Ogre::MaterialPtr generate(const Ogre::Terrain* terrain) override
    {
        Ogre::MaterialPtr material = Ogre::TerrainMaterialGeneratorA::generate(terrain);
        ApplyTerrainLightMask(material);
        return material;
    }

    Ogre::MaterialPtr generateForCompositeMap(const Ogre::Terrain* terrain) override
    {
        Ogre::MaterialPtr material = Ogre::TerrainMaterialGeneratorA::generateForCompositeMap(terrain);
        ApplyTerrainLightMask(material);
        return material;
    }

private:
    static void ApplyTerrainLightMask(const Ogre::MaterialPtr& material)
    {
        if (!material)
            return;

        for (unsigned short technique_index = 0;
             technique_index < material->getNumTechniques(); ++technique_index)
        {
            Ogre::Technique* technique = material->getTechnique(technique_index);
            for (unsigned short pass_index = 0; pass_index < technique->getNumPasses(); ++pass_index)
            {
                technique->getPass(pass_index)->setLightMask(GfxScene::TERRAIN_MAIN_LIGHT_PASS_MASK);
            }
        }
    }
};

Ogre::MaterialPtr Terrn2CustomMaterial::generate(const Ogre::Terrain* terrain)
{
    const Ogre::String& matName = terrain->getMaterialName();

    Ogre::MaterialPtr mat = Ogre::MaterialManager::getSingleton().getByName(matName);
    if (mat) 
        Ogre::MaterialManager::getSingleton().remove(matName);

    // Set Ogre material
    mat = Ogre::MaterialManager::getSingleton().getByName(m_material_name);

    // Clone material
    if(m_clone_material)
    {
        mat = mat->clone(matName);
        m_material_name = matName;
    }

    // Add normalmap
    if(m_add_normal_map)
    {
        // Get default pass
        Ogre::Pass *p = mat->getTechnique(0)->getPass(0);

        // Add terrain's global normalmap to renderpass so the fragment program can find it.
        Ogre::TextureUnitState *tu = p->createTextureUnitState(matName+"/nm");

        Ogre::TexturePtr nmtx = terrain->getTerrainNormalMap();
        tu->_setTexturePtr(nmtx);
    }

    return mat;
};

// ----------------------------------------------------------------------------

#define XZSTR(X,Z)   String("[") + TOSTRING(X) + String(",") + TOSTRING(Z) + String("]")

TerrainGeometryManager::TerrainGeometryManager(Terrain* terrainManager)
    : mHeightData(nullptr)
    , mIsFlat(false)
    , mMinHeight(0.0f)
    , mMaxHeight(std::numeric_limits<float>::min())
    , m_was_new_geometry_generated(false)
    , terrainManager(terrainManager)
    , m_ogre_terrain_group(nullptr)
{
}

TerrainGeometryManager::~TerrainGeometryManager()
{
    if (m_ogre_terrain_group != nullptr)
    {
        m_ogre_terrain_group->removeAllTerrains();
    }
}

/// @author Ported from OGRE engine, www.ogre3d.org, file OgreTerrain.cpp
float TerrainGeometryManager::getHeightAtTerrainPosition(Real x, Real y)
{
    // get left / bottom points (rounded down)
    Real factor = (Real)mSize - 1.0f;
    Real invFactor = 1.0f / factor;

    long startX = static_cast<long>(x * factor);
    long startY = static_cast<long>(y * factor);
    long endX = startX + 1;
    long endY = startY + 1;

    // now get points in terrain space (effectively rounding them to boundaries)
    // note that we do not clamp! We need a valid plane
    Real startXTS = startX * invFactor;
    Real startYTS = startY * invFactor;
    Real endXTS = endX * invFactor;
    Real endYTS = endY * invFactor;

    // get parametric from start coord to next point
    Real xParam = (x * factor - startX);
    Real yParam = (y * factor - startY);

    /* For even / odd tri strip rows, triangles are this shape:
    even     odd
    3---2   3---2
    | / |   | \ |
    0---1   0---1
    */

    // Build all 4 positions in terrain space, using point-sampled height
    Vector3 v0(startXTS, startYTS, mHeightData[startY * mSize + startX]);
    Vector3 v1(endXTS  , startYTS, mHeightData[startY * mSize + endX]);
    Vector3 v2(endXTS  , endYTS  , mHeightData[endY   * mSize + endX]);
    Vector3 v3(startXTS, endYTS  , mHeightData[endY   * mSize + startX]);

    // define this plane in terrain space
    Vector3 normal;
    Real d;
    if (startY % 2)
    {
        // odd row
        bool secondTri = ((1.0 - yParam) > xParam);
        if (secondTri)
        {
            normal = (v1 - v0).crossProduct(v3 - v0);
            d = -normal.dotProduct(v0);
        }
        else
        {
            normal = (v2 - v1).crossProduct(v3 - v1);
            d = -normal.dotProduct(v1);
        }
    }
    else
    {
        // even row
        bool secondTri = (yParam > xParam);
        if (secondTri)
        {
            normal = (v2 - v0).crossProduct(v3 - v0);
            d = -normal.dotProduct(v0);
        }
        else
        {
            normal = (v1 - v0).crossProduct(v2 - v0);
            d = -normal.dotProduct(v0);
        }
    }

    // Solve plane equation for z
    return (-normal.x * x - normal.y * y - d) / normal.z;
}

float TerrainGeometryManager::getHeightAt(float x, float z)
{
    if (m_spec->is_flat)
        return 0.0f;

    float tx = (x - mBase - mPos.x) / ((mSize - 1) *  mScale);
    float ty = (z + mBase - mPos.z) / ((mSize - 1) * -mScale);

    if (tx <= 0.0f || ty <= 0.0f || tx >= 1.0f || ty >= 1.0f)
        return terrainManager->GetDef()->water_bottom_height;
    else if (mIsFlat)
        return mMinHeight;

    return getHeightAtTerrainPosition(tx, ty);
}

Ogre::Vector3 TerrainGeometryManager::getNormalAt(float x, float y, float z)
{
    const float precision = 0.1f;
    Vector3 normal(getHeightAt(x - precision, z) - y, precision, y - getHeightAt(x, z + precision));
    normal.normalise();
    return normal;
}

bool TerrainGeometryManager::InitTerrain(std::string otc_filename)
{
    OTCParser otc_parser;

    // Load main *.otc file
    try
    {
        DataStreamPtr ds_config = ResourceGroupManager::getSingleton().openResource(otc_filename);
        if (!ds_config || !ds_config->isReadable())
        {
            RoR::LogFormat("[RoR|Terrain] Cannot read main *.otc file [%s].", otc_filename.c_str());
            return false;
        }
        if (!otc_parser.LoadMasterConfig(ds_config, otc_filename.c_str()))
        {
            return false; // Error already reported
        }
    }
    catch (...)
    {
        RoR::HandleGenericException(fmt::format("TerrainGeometryManager::InitTerrain({})", otc_filename));
        // If we stop parsing we might break some legacy maps
        //return false;
    }

    // Load *.otc files for pages
    for (OTCPage& page : otc_parser.GetDefinition()->pages)
    {
        if (page.pageconf_filename.empty())
        {
            continue; // For backwards compatibility.
        }

        try
        {
            DataStreamPtr ds_page = ResourceGroupManager::getSingleton().openResource(page.pageconf_filename);
            if (!ds_page || !ds_page->isReadable())
            {
                RoR::LogFormat("[RoR|Terrain] Cannot read file [%s].", page.pageconf_filename.c_str());
                return false;
            }

            // NOTE: Empty file is accepted (leaving all values to defaults) for backwards compatibility.
            if (!otc_parser.LoadPageConfig(ds_page, page, page.pageconf_filename.c_str()))
            {
                return false; // Error already logged
            }
        }
        catch (...)
        {
            RoR::HandleGenericException(fmt::format("TerrainGeometryManager::InitTerrain({})", page.pageconf_filename));
            // If we stop parsing we might break some legacy maps
            // return false;
        }
    }

    m_spec = otc_parser.GetDefinition();

    const std::string cache_filename_format = m_spec->cache_filename_base + "_OGRE_" + TOSTRING(OGRE_VERSION) + "_";

    m_ogre_terrain_group = OGRE_NEW TerrainGroup(App::GetGfxScene()->GetSceneManager(), Ogre::Terrain::ALIGN_X_Z, m_spec->page_size, m_spec->world_size);
    m_ogre_terrain_group->setFilenameConvention(cache_filename_format, "mapbin");
    m_ogre_terrain_group->setOrigin(m_spec->origin_pos);
    m_ogre_terrain_group->setResourceGroup(RGN_CACHE);

    configureTerrainDefaults();

    for (OTCPage& page : m_spec->pages)
    {
        this->SetupGeometry(page, m_spec->is_flat);
    }

    // sync load since we want everything in place when we start
    App::GetGuiManager()->LoadingWindow.SetProgress(44, _L("Loading terrain pages ..."));
    m_ogre_terrain_group->loadAllTerrains(true);

    Ogre::Terrain* terrain = m_ogre_terrain_group->getTerrain(0, 0);

    if (terrain == nullptr)
        return true;

    mHeightData = terrain->getHeightData();
    mSize = terrain->getSize();
    const float world_size = terrain->getWorldSize();
    mBase = -world_size * 0.5f;
    mScale = world_size / (Real)(mSize - 1);
    mPos = terrain->getPosition();

    // terrain->getMinHeight() / terrain->getMaxHeight() seem to be unreliable ~ ulteq 12/18
    for (int x = 0; x < mSize; x++)
    {
        for (int y = 0; y < mSize; y++)
        {
            float h = mHeightData[y * mSize + x];
            mMinHeight = std::min(h, mMinHeight);
            mMaxHeight = std::max(mMaxHeight, h);
        }
    }
    mIsFlat = std::abs(mMaxHeight - mMinHeight) < std::numeric_limits<float>::epsilon();

    if (m_was_new_geometry_generated)
    {
        // update the blend maps
        if (terrainManager->GetDef()->custom_material_name.empty())
        {
            for (OTCPage& page : m_spec->pages)
            {
                Ogre::Terrain* terrain = m_ogre_terrain_group->getTerrain(page.pos_x, page.pos_z);

                if (terrain != nullptr)
                {
                    this->SetupLayers(page, terrain);
                    this->SetupBlendMaps(page, terrain);
                }
            }
        }

        // always save the results when it was imported
        if (!m_spec->disable_cache)
        {
            App::GetGuiManager()->LoadingWindow.SetProgress(50, _L("Saving all terrain pages ..."));
            m_ogre_terrain_group->saveAllTerrains(false);
        }
    }
    else
    {
        LOG(" *** Terrain loaded from cache ***");
    }

    m_ogre_terrain_group->freeTemporaryResources();
    return true;
}

void TerrainGeometryManager::updateLightMap()
{
    TerrainGroup::TerrainIterator ti = m_ogre_terrain_group->getTerrainIterator();

    while (ti.hasMoreElements())
    {
        Ogre::Terrain* terrain = ti.getNext()->instance;
        if (!terrain)
            continue;

        if (!terrain->isDerivedDataUpdateInProgress())
        {
            terrain->dirtyLightmap();
            terrain->updateDerivedData();
        }
    }
}

void TerrainGeometryManager::UpdateMainLightPosition()
{
    Light* light = terrainManager->getMainLight();
    TerrainGlobalOptions* terrainOptions = TerrainGlobalOptions::getSingletonPtr();
    if (light)
    {
        terrainOptions->setLightMapDirection(light->getDerivedDirection());
        terrainOptions->setCompositeMapDiffuse(light->getDiffuseColour());
    }
    terrainOptions->setCompositeMapAmbient(App::GetGfxScene()->GetSceneManager()->getAmbientLight());

    m_ogre_terrain_group->update();
}

void TerrainGeometryManager::configureTerrainDefaults()
{
    if (!TerrainGlobalOptions::getSingletonPtr())
    {
        OGRE_NEW TerrainGlobalOptions();
    }

    TerrainGlobalOptions* terrainOptions = TerrainGlobalOptions::getSingletonPtr();
    std::string const & custom_mat = terrainManager->GetDef()->custom_material_name;
    if (!custom_mat.empty())
    {
        terrainOptions->setDefaultMaterialGenerator(
            Ogre::TerrainMaterialGeneratorPtr(new Terrn2CustomMaterial(custom_mat, false, true)));
    }
    else
    {
        terrainOptions->setDefaultMaterialGenerator(
            Ogre::TerrainMaterialGeneratorPtr(new TrusslineTerrainMaterialGenerator()));
    }
    // Configure global
    terrainOptions->setMaxPixelError(m_spec->max_pixel_error);

    // Important to set these so that the terrain knows what to use for derived (non-realtime) data
    Light* light = terrainManager->getMainLight();
    if (light)
    {
        terrainOptions->setLightMapDirection(light->getDerivedDirection());
        if (custom_mat.empty())
        {
            terrainOptions->setCompositeMapDiffuse(light->getDiffuseColour());
        }
    }
    terrainOptions->setCompositeMapAmbient(App::GetGfxScene()->GetSceneManager()->getAmbientLight());

    // Configure default import settings for if we use imported image
    Ogre::Terrain::ImportData& defaultimp = m_ogre_terrain_group->getDefaultImportSettings();
    defaultimp.terrainSize  = m_spec->page_size; // the heightmap size
    defaultimp.worldSize    = m_spec->world_size; // this is the scaled up size, like 12km
    defaultimp.inputScale   = m_spec->world_size_y;
    defaultimp.minBatchSize = m_spec->batch_size_min;
    defaultimp.maxBatchSize = m_spec->batch_size_max;

    // optimizations
    Ogre::TerrainMaterialGeneratorA::SM2Profile* matProfile = nullptr;
    if (custom_mat.empty())
    {
        matProfile = static_cast<Ogre::TerrainMaterialGeneratorA::SM2Profile*>(terrainOptions->getDefaultMaterialGenerator()->getActiveProfile());
        if (matProfile)
        {
            matProfile->setLightmapEnabled(m_spec->lightmap_enabled);
            // Fix for OpenGL, otherwise terrains are black
            if (Root::getSingleton().getRenderSystem()->getName() == "OpenGL Rendering Subsystem")
            {
                matProfile->setLayerNormalMappingEnabled(true);
                matProfile->setLayerSpecularMappingEnabled(true);
            }
            else
            {
                matProfile->setLayerNormalMappingEnabled(m_spec->norm_map_enabled);
                matProfile->setLayerSpecularMappingEnabled(m_spec->spec_map_enabled);
            }
            matProfile->setLayerParallaxMappingEnabled(m_spec->parallax_enabled);

            // Do not "fix" the V-99 terrain darkening by raising this
            // generator's shader light count (TerrainMaterialGeneratorA's
            // constructor pins mMainRenderState->setLightCount(1), and
            // getMainRenderState() is public, so it is tempting). Measured on
            // the Redmi (V-100): a count of 2 still darkens, and 8 fixes the
            // visual but costs 31% render time - 22.3 fps against the 29.9 fps
            // baseline. The count would also have to scale with every lamp of
            // every spawned vehicle. TrusslineTerrainMaterialGenerator now
            // reserves a light-mask bit for the sun, preserving this one-light
            // budget without allowing flare lights to displace it.

            // setGlobalColourMapEnabled and setReceiveDynamicShadowsDepth were
            // fork-only knobs; the stock SM2Profile has neither. The global
            // colour map is a per-Terrain property in OGRE 14
            // (Terrain::setGlobalColourMapEnabled), and shadow depth is handled
            // by ShadowManager via setReceiveDynamicShadowsPSSM.
            // TODO(Phase 3): honour m_spec->global_colormap_enabled per-terrain.

            terrainManager->getShadowManager()->updateTerrainMaterial(matProfile);
        }
    }

    terrainOptions->setLayerBlendMapSize   (m_spec->layer_blendmap_size);
    terrainOptions->setCompositeMapSize    (m_spec->composite_map_size);
    terrainOptions->setCompositeMapDistance(m_spec->composite_map_distance);
    terrainOptions->setSkirtSize           (m_spec->skirt_size);
    terrainOptions->setLightMapSize        (m_spec->lightmap_size);

    if (custom_mat.empty())
    {
        if (matProfile->getReceiveDynamicShadowsPSSM())
        {
            terrainOptions->setCastsDynamicShadows(true);
        }
    }

    terrainOptions->setUseRayBoxDistanceCalculation(false);

    //TODO: Make this only when hydrax is enabled.
    terrainOptions->setUseVertexCompressionWhenAvailable(false);

    // HACK: Load the single page config now
    // This is how it "worked before" ~ only_a_ptr, 04/2017
    if (!m_spec->pages.empty())
    {
        this->SetupLayers(*m_spec->pages.begin(), nullptr);
    }
}

// if terrain is set, we operate on the already loaded terrain
void TerrainGeometryManager::SetupLayers(RoR::OTCPage& page, Ogre::Terrain *terrain)
{
    if (page.num_layers == 0)
        return;

    Ogre::Terrain::ImportData& defaultimp = m_ogre_terrain_group->getDefaultImportSettings();

    if (!terrain)
        defaultimp.layerList.resize(page.num_layers);

    int layer_idx = 0;

    for (OTCLayer& layer : page.layers)
    {
        if (!terrain)
        {
            defaultimp.layerList[layer_idx].worldSize = layer.world_size;
            defaultimp.layerList[layer_idx].textureNames.push_back(layer.diffusespecular_filename);
            defaultimp.layerList[layer_idx].textureNames.push_back(layer.normalheight_filename);
        }
        else
        {
            terrain->setLayerWorldSize(layer_idx, layer.world_size);
            terrain->setLayerTextureName(layer_idx, 0, layer.diffusespecular_filename);
            terrain->setLayerTextureName(layer_idx, 1, layer.normalheight_filename);
        }

        layer_idx++;
    }
    LOG("done loading page: loaded " + TOSTRING(layer_idx) + " layers");
}

void TerrainGeometryManager::SetupBlendMaps(OTCPage& page, Ogre::Terrain* terrain )
{
    const int layerCount = terrain->getLayerCount();
    auto layer_def_itor = page.layers.begin();

    if (page.layers.size() < 2)
    {
        LOG(fmt::format("[RoR|Terrain] Page {}-{} has no blend layers defined, blendmap will not be set up.", page.pos_x, page.pos_z));
        return;
    }

    ++layer_def_itor;
    for (int i = 1; i < layerCount; i++)
    {
        if (layer_def_itor->blendmap_filename.empty())
            continue;

        Ogre::Image img;
        try
        {
            img.load(layer_def_itor->blendmap_filename, ResourceGroupManager::AUTODETECT_RESOURCE_GROUP_NAME);
        }
        catch (Exception& e)
        {
            LOG("Error loading blendmap: " + layer_def_itor->blendmap_filename + " : " + e.getFullDescription());
            continue;
        }

        TerrainLayerBlendMap* blendmap = terrain->getLayerBlendMap(i);

        // resize that blending map so it will fit
        const Ogre::uint32 blendmapSize = terrain->getLayerBlendMapSize();
        if (img.getWidth() != blendmapSize)
            img.resize(blendmapSize, blendmapSize);

        // now to the ugly part
        float* ptr = blendmap->getBlendPointer();
        for (Ogre::uint32 z = 0; z != blendmapSize; z++)
        {
            for (Ogre::uint32 x = 0; x != blendmapSize; x++)
            {
                Ogre::ColourValue c = img.getColourAt(x, z, 0);
                const float alpha = layer_def_itor->alpha;
                if (layer_def_itor->blend_mode == 'R')
                    *ptr++ = c.r * alpha;
                else if (layer_def_itor->blend_mode == 'G')
                    *ptr++ = c.g * alpha;
                else if (layer_def_itor->blend_mode == 'B')
                    *ptr++ = c.b * alpha;
                else if (layer_def_itor->blend_mode == 'A')
                    *ptr++ = c.a * alpha;
            }
        }
        blendmap->dirty();
        blendmap->update();
        ++layer_def_itor;
    }

    if (m_spec->blendmap_dbg_enabled)
    {
        for (int i = 1; i < layerCount; i++)
        {
            Ogre::TerrainLayerBlendMap* blendMap = terrain->getLayerBlendMap(i);
            Ogre::uint32 blendmapSize = terrain->getLayerBlendMapSize();
            Ogre::Image img;
            unsigned short* idata = OGRE_ALLOC_T(unsigned short, blendmapSize * blendmapSize, Ogre::MEMCATEGORY_RESOURCE);
            float scale = 65535.0f;
            for (unsigned int x = 0; x < blendmapSize; x++)
                for (unsigned int z = 0; z < blendmapSize; z++)
                    idata[x + z * blendmapSize] = (unsigned short)(blendMap->getBlendValue(x, blendmapSize - z) * scale);
            img.loadDynamicImage((Ogre::uchar*)(idata), blendmapSize, blendmapSize, Ogre::PF_L16);
            std::string fileName = "blendmap_layer_" + Ogre::StringConverter::toString(i) + ".png";
            img.save(fileName);
            OGRE_FREE(idata, Ogre::MEMCATEGORY_RESOURCE);
        }
    }
}

// Internal helper
bool LoadHeightmap(OTCPage& page, Image& img)
{
    if (page.heightmap_filename.empty())
    {
        LOG("[RoR|Terrain] Empty Heightmap provided in OTC, please use 'Flat=1' instead");
        return false;
    }

    if (page.heightmap_filename.find(".raw") != String::npos)
    {
        // load raw data
        DataStreamPtr stream = ResourceGroupManager::getSingleton().openResource(page.heightmap_filename);
        LOG("[RoR|Terrain] loading RAW image: " + TOSTRING(stream->size()) + " / " + TOSTRING(page.raw_size*page.raw_size*page.raw_bpp));
        PixelFormat pix_format = (page.raw_bpp == 2) ? PF_L16 : PF_L8;
        img.loadRawData(stream, page.raw_size, page.raw_size, 1, pix_format);
    }
    else
    {
        img.load(page.heightmap_filename, ResourceGroupManager::DEFAULT_RESOURCE_GROUP_NAME);
    }

    if (page.raw_flip_x)
        img.flipAroundX();
    if (page.raw_flip_y)
        img.flipAroundY();

    return true;
}

void TerrainGeometryManager::SetupGeometry(RoR::OTCPage& page, bool flat)
{
    if (flat)
    {
        // very simple, no height data to load at all
        m_ogre_terrain_group->defineTerrain(page.pos_x, page.pos_z, 0.0f);
        return;
    }

    const std::string page_cache_filename = m_ogre_terrain_group->generateFilename(page.pos_x, page.pos_z);
    const std::string res_group = m_ogre_terrain_group->getResourceGroup();
    if (!m_spec->disable_cache && ResourceGroupManager::getSingleton().resourceExists(res_group, page_cache_filename))
    {
        // load from cache
        m_ogre_terrain_group->defineTerrain(page.pos_x, page.pos_z);
    }
    else
    {
        Image img;
        if (LoadHeightmap(page, img))
        {
            m_ogre_terrain_group->defineTerrain(page.pos_x, page.pos_z, &img);
            m_was_new_geometry_generated = true;
        }
        else
        {
            // fall back to no heightmap
            m_ogre_terrain_group->defineTerrain(page.pos_x, page.pos_z, 0.0f);
        }
    }
}

Ogre::Vector3 TerrainGeometryManager::getMaxTerrainSize()
{
    return Vector3(m_spec->world_size_x, mMaxHeight, m_spec->world_size_z);
}

