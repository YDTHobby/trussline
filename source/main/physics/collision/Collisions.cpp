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

#include "Collisions.h"

#include "Application.h"
#include "ApproxMath.h"
#include "Actor.h"
#include "ActorManager.h"
#include "ErrorUtils.h"
#include "GameContext.h"
#include "GfxScene.h"
#include "Landusemap.h"
#include "Language.h"
#include "MovableText.h"
#include "PlatformUtils.h"
#include "ScriptEngine.h"
#include "Terrain.h"
#include "Vec3Ogre.h"

using namespace RoR;

// some gcc fixes
#if OGRE_PLATFORM == OGRE_PLATFORM_LINUX
#pragma GCC diagnostic ignored "-Wfloat-equal"
#endif //OGRE_PLATFORM_LINUX

using namespace Ogre;
using namespace RoR;

Collisions::Collisions(Ogre::Vector3 terrn_size):
      forcecam(false)
    , m_terrain_size(terrn_size)
    , forcecampos(Ogre::Vector3::ZERO)
{
    loadDefaultModels();
    defaultgm = getGroundModelByString("concrete");
    defaultgroundgm = getGroundModelByString("gravel");

}

Collisions::~Collisions()
{
    if (landuse) delete landuse;
}

int Collisions::loadDefaultModels()
{
    return loadGroundModelsConfigFile(PathCombine(App::sys_config_dir->getStr(), "ground_models.cfg"));
}

int Collisions::loadGroundModelsConfigFile(Ogre::String filename)
{
    String group = "";
    try
    {
        group = ResourceGroupManager::getSingleton().findGroupContainingResource(filename);
    }
    catch (...)
    {
        // we wont catch anything, since the path could be absolute as well, then the group is not found
    }

    Ogre::ConfigFile cfg;
    try
    {
        // try to load directly otherwise via resource group
        if (group == "")
            cfg.loadDirect(filename);
        else
            cfg.loadFromResourceSystem(filename, group, "\x09:=", true);
    }
    catch (Ogre::Exception& e)
    {
        ErrorUtils::ShowError("Error while loading ground model", e.getFullDescription());
        return 1;
    }

    // parse the whole config
    parseGroundConfig(&cfg);

    // after it was parsed, resolve the dependencies
    std::map<Ogre::String, ground_model_t>::iterator it;
    for (it=ground_models.begin(); it!=ground_models.end(); it++)
    {
        if (!strlen(it->second.basename)) continue; // no base, normal material
        String bname = String(it->second.basename);
        if (ground_models.find(bname) == ground_models.end()) continue; // base not found!
        // copy the values from the base if not set otherwise
        ground_model_t *thisgm = &(it->second);
        ground_model_t *basegm = &ground_models[bname];
        memcpy(thisgm, basegm, sizeof(ground_model_t));
        // re-set the name
        strncpy(thisgm->name, it->first.c_str(), 255);
        // after that we need to reload the config to overwrite settings of the base
        parseGroundConfig(&cfg, it->first);
    }
    // check the version
    if (this->collision_version != LATEST_GROUND_MODEL_VERSION)
    {
        ErrorUtils::ShowError(_L("Configuration error"), _L("Your ground configuration is too old. Copy skeleton/config/ground_models.cfg into the Trussline config directory."));
        exit(124);
    }
    return 0;
}


void Collisions::parseGroundConfig(Ogre::ConfigFile *cfg, String groundModel)
{
    Ogre::ConfigFile::SectionIterator seci = cfg->getSectionIterator();

    Ogre::String secName, kname, kvalue;
    while (seci.hasMoreElements())
    {
        secName = seci.peekNextKey();
        Ogre::ConfigFile::SettingsMultiMap *settings = seci.getNext();

        if (!groundModel.empty() && secName != groundModel) continue;

        Ogre::ConfigFile::SettingsMultiMap::iterator i;
        for (i = settings->begin(); i != settings->end(); ++i)
        {
            kname = i->first;
            kvalue = i->second;
            // we got all the data available now, processing now
            if (secName == "general" || secName == "config")
            {
                // set some class properties accoring to the information in this section
                if (kname == "version") this->collision_version = StringConverter::parseInt(kvalue);
            } else
            {
                // we assume that all other sections are separate ground types!
                if (ground_models.find(secName) == ground_models.end())
                {
                    // ground models not known yet, init it!
                    ground_models[secName] = ground_model_t();
                    // clear it
                    memset(&ground_models[secName], 0, sizeof(ground_model_t));
                    // set some default values
                    ground_models[secName].alpha = 2.0f;
                    ground_models[secName].strength = 1.0f;
                    // some fx defaults
                    ground_models[secName].fx_particle_amount = 20;
                    ground_models[secName].fx_particle_min_velo = 5;
                    ground_models[secName].fx_particle_max_velo = 99999;
                    ground_models[secName].fx_particle_velo_factor = 0.7f;
                    ground_models[secName].fx_particle_fade = -1;
                    ground_models[secName].fx_particle_timedelta = 1;
                    ground_models[secName].fx_particle_ttl = 2;
                    strncpy(ground_models[secName].name, secName.c_str(), 255);

                }

                if (kname == "adhesion velocity") ground_models[secName].va = StringConverter::parseReal(kvalue);
                else if (kname == "static friction coefficient") ground_models[secName].ms = StringConverter::parseReal(kvalue);
                else if (kname == "sliding friction coefficient") ground_models[secName].mc = StringConverter::parseReal(kvalue);
                else if (kname == "hydrodynamic friction") ground_models[secName].t2 = StringConverter::parseReal(kvalue);
                else if (kname == "stribeck velocity") ground_models[secName].vs = StringConverter::parseReal(kvalue);
                else if (kname == "alpha") ground_models[secName].alpha = StringConverter::parseReal(kvalue);
                else if (kname == "strength") ground_models[secName].strength = StringConverter::parseReal(kvalue);
                else if (kname == "base") strncpy(ground_models[secName].basename, kvalue.c_str(), 255);
                else if (kname == "fx_type")
                {
                    if (kvalue == "PARTICLE")
                        ground_models[secName].fx_type = FX_PARTICLE;
                    else if (kvalue == "HARD")
                        ground_models[secName].fx_type = FX_HARD;
                    else if (kvalue == "DUSTY")
                        ground_models[secName].fx_type = FX_DUSTY;
                    else if (kvalue == "CLUMPY")
                        ground_models[secName].fx_type = FX_CLUMPY;
                }
                else if (kname == "fx_particle_name") strncpy(ground_models[secName].particle_name, kvalue.c_str(), 255);
                else if (kname == "fx_colour") ground_models[secName].fx_colour = StringConverter::parseColourValue(kvalue);
                else if (kname == "fx_particle_amount") ground_models[secName].fx_particle_amount = StringConverter::parseInt(kvalue);
                else if (kname == "fx_particle_min_velo") ground_models[secName].fx_particle_min_velo = StringConverter::parseReal(kvalue);
                else if (kname == "fx_particle_max_velo") ground_models[secName].fx_particle_max_velo = StringConverter::parseReal(kvalue);
                else if (kname == "fx_particle_fade") ground_models[secName].fx_particle_fade = StringConverter::parseReal(kvalue);
                else if (kname == "fx_particle_timedelta") ground_models[secName].fx_particle_timedelta = StringConverter::parseReal(kvalue);
                else if (kname == "fx_particle_velo_factor") ground_models[secName].fx_particle_velo_factor = StringConverter::parseReal(kvalue);
                else if (kname == "fx_particle_ttl") ground_models[secName].fx_particle_ttl = StringConverter::parseReal(kvalue);


                else if (kname == "fluid density") ground_models[secName].fluid_density = StringConverter::parseReal(kvalue);
                else if (kname == "flow consistency index") ground_models[secName].flow_consistency_index = StringConverter::parseReal(kvalue);
                else if (kname == "flow behavior index") ground_models[secName].flow_behavior_index = StringConverter::parseReal(kvalue);
                else if (kname == "solid ground level") ground_models[secName].solid_ground_level = StringConverter::parseReal(kvalue);
                else if (kname == "drag anisotropy") ground_models[secName].drag_anisotropy = StringConverter::parseReal(kvalue);

            }
        }

        if (!groundModel.empty()) break; // we dont need to go through the other sections
    }
}

void Collisions::setupLandUse(const char *configfile)
{
#ifdef USE_PAGED
    if (landuse) return;
    landuse = new Landusemap(configfile);
#else
    LOG("RoR was not compiled with PagedGeometry support. You cannot use Landuse maps with it.");
#endif //USE_PAGED
}

int Collisions::addCollisionBox(bool rotating, bool virt, Vector3 pos, Ogre::Vector3 rot, Ogre::Vector3 l, Ogre::Vector3 h, Ogre::Vector3 sr, const Ogre::String &eventname, const Ogre::String &instancename, const Ogre::String& reverb_preset_name, bool forcecam, Ogre::Vector3 campos, Ogre::Vector3 sc /* = Vector3::UNIT_SCALE */, Ogre::Vector3 dr /* = Vector3::ZERO */, CollisionEventFilter event_filter /* = EVENT_ALL */, int scripthandler /* = -1 */)
{
    Quaternion rotation  = Quaternion(Degree(rot.x), Vector3::UNIT_X) * Quaternion(Degree(rot.y), Vector3::UNIT_Y) * Quaternion(Degree(rot.z), Vector3::UNIT_Z);
    Quaternion direction = Quaternion(Degree(dr.x), Vector3::UNIT_X) * Quaternion(Degree(dr.y), Vector3::UNIT_Y) * Quaternion(Degree(dr.z), Vector3::UNIT_Z);
    int coll_box_index = (int)m_collision_boxes.size();
    collision_box_t coll_box;

    coll_box.enabled = true;

    // set refined box anyway
    coll_box.relo = l*sc;
    coll_box.rehi = h*sc;

    // calculate selfcenter anyway
    coll_box.selfcenter  = coll_box.relo;
    coll_box.selfcenter += coll_box.rehi;
    coll_box.selfcenter *= 0.5;

    // and center too (we need it)
    coll_box.center = pos;
    coll_box.virt = virt;
    coll_box.event_filter = event_filter;

    // camera stuff
    coll_box.camforced = forcecam;
    if (forcecam)
    {
        coll_box.campos = coll_box.center + rotation * campos;
    }

    // audio stuff
    if (!reverb_preset_name.empty())
    {
        coll_box.reverb_preset_name = reverb_preset_name;
    }

    // first, self-rotate
    if (rotating)
    {
        // we have a self-rotated block
        coll_box.selfrotated = true;
        coll_box.selfrot     = Quaternion(Degree(sr.x), Vector3::UNIT_X) * Quaternion(Degree(sr.y), Vector3::UNIT_Y) * Quaternion(Degree(sr.z), Vector3::UNIT_Z);
        coll_box.selfunrot   = coll_box.selfrot.Inverse();
    } else
    {
        coll_box.selfrotated = false;
    }

    coll_box.eventsourcenum = -1;

    if (!eventname.empty())
    {
        //LOG("COLL: adding "+TOSTRING(free_eventsource)+" "+String(instancename)+" "+String(eventname));
        // this is event-generating
        eventsources[free_eventsource].es_box_name = eventname;
        eventsources[free_eventsource].es_instance_name = instancename;
        eventsources[free_eventsource].es_script_handler = scripthandler;
        eventsources[free_eventsource].es_cbox = coll_box_index;
        eventsources[free_eventsource].es_direction = direction;
        eventsources[free_eventsource].es_enabled = true;
        coll_box.eventsourcenum = free_eventsource;
        free_eventsource++;
    }

    // next, global rotate
    if (fabs(rot.x) < 0.0001f && fabs(rot.y) < 0.0001f && fabs(rot.z) < 0.0001f)
    {
        // unrefined box
        coll_box.refined = false;
    } else
    {
        // refined box
        coll_box.refined = true;
        // build rotation
        coll_box.rot   = rotation;
        coll_box.unrot = rotation.Inverse();
    }

    // set raw box
    // 8 points of a cube
    if (coll_box.selfrotated || coll_box.refined)
    {
        coll_box.debug_verts[0] = Ogre::Vector3(l.x, l.y, l.z) * sc;
        coll_box.debug_verts[1] = Ogre::Vector3(h.x, l.y, l.z) * sc;
        coll_box.debug_verts[2] = Ogre::Vector3(l.x, h.y, l.z) * sc;
        coll_box.debug_verts[3] = Ogre::Vector3(h.x, h.y, l.z) * sc;
        coll_box.debug_verts[4] = Ogre::Vector3(l.x, l.y, h.z) * sc;
        coll_box.debug_verts[5] = Ogre::Vector3(h.x, l.y, h.z) * sc;
        coll_box.debug_verts[6] = Ogre::Vector3(l.x, h.y, h.z) * sc;
        coll_box.debug_verts[7] = Ogre::Vector3(h.x, h.y, h.z) * sc;

        // rotate box
        if (coll_box.selfrotated)
            for (int i=0; i < 8; i++)
            {
                coll_box.debug_verts[i]=coll_box.debug_verts[i]-coll_box.selfcenter;
                coll_box.debug_verts[i]=coll_box.selfrot*coll_box.debug_verts[i];
                coll_box.debug_verts[i]=coll_box.debug_verts[i]+coll_box.selfcenter;
            }
            if (coll_box.refined)
            {
                for (int i=0; i < 8; i++)
                {
                    coll_box.debug_verts[i] = coll_box.rot * coll_box.debug_verts[i];
                }
            }
            // find min/max
            coll_box.lo = coll_box.debug_verts[0];
            coll_box.hi = coll_box.debug_verts[0];
            for (int i=1; i < 8; i++)
            {
                coll_box.lo.makeFloor(coll_box.debug_verts[i]);
                coll_box.hi.makeCeil(coll_box.debug_verts[i]);
            }
            // set absolute coords
            coll_box.lo += pos;
            coll_box.hi += pos;
    } else
    {
        // unrefined box
        coll_box.lo = pos + coll_box.relo;
        coll_box.hi = pos + coll_box.rehi;
        Vector3 d = (coll_box.rehi - coll_box.relo);
        coll_box.debug_verts[0] = coll_box.relo;
        coll_box.debug_verts[1] = coll_box.relo;	coll_box.debug_verts[1].x += d.x;
        coll_box.debug_verts[2] = coll_box.relo;                          coll_box.debug_verts[2].y += d.y;
        coll_box.debug_verts[3] = coll_box.relo; coll_box.debug_verts[3].x += d.x; coll_box.debug_verts[3].y += d.y;
        coll_box.debug_verts[4] = coll_box.relo;                                                   coll_box.debug_verts[4].z += d.z;
        coll_box.debug_verts[5] = coll_box.relo; coll_box.debug_verts[5].x += d.x;                          coll_box.debug_verts[5].z += d.z;
        coll_box.debug_verts[6] = coll_box.relo; coll_box.debug_verts[6].y += d.y;                          coll_box.debug_verts[6].z += d.z;
        coll_box.debug_verts[7] = coll_box.relo; coll_box.debug_verts[7].x += d.x; coll_box.debug_verts[7].y += d.y; coll_box.debug_verts[7].z += d.z;
    }

    // register this collision box in the index
    Vector3 ilo = Ogre::Vector3(coll_box.lo / Ogre::Real(CELL_SIZE));
    Vector3 ihi = Ogre::Vector3(coll_box.hi / Ogre::Real(CELL_SIZE));

    // clamp between 0 and MAXIMUM_CELL;
    ilo.makeCeil(Ogre::Vector3(0.0f));
    ilo.makeFloor(Ogre::Vector3(MAXIMUM_CELL));
    ihi.makeCeil(Ogre::Vector3(0.0f));
    ihi.makeFloor(Ogre::Vector3(MAXIMUM_CELL));

    for (int i = ilo.x; i <= ihi.x; i++)
    {
        for (int j = ilo.z; j <= ihi.z; j++)
        {
            hash_add(i, j, coll_box_index,coll_box.hi.y);
        }
    }

    m_collision_aab.merge(SimAxisAlignedBox(
        ToVec3(coll_box.lo), ToVec3(coll_box.hi)));
    m_collision_boxes.push_back(coll_box);
    return coll_box_index;
}

Ogre::AxisAlignedBox Collisions::getCollisionAAB()
{
    Ogre::AxisAlignedBox result;
    if (m_collision_aab.isInfinite())
        result.setInfinite();
    else if (m_collision_aab.isFinite())
        result.setExtents(ToOgreVector3(m_collision_aab.getMinimum()),
            ToOgreVector3(m_collision_aab.getMaximum()));
    return result;
}

void Collisions::envokeScriptCallback(collision_box_t *cbox, node_t *node)
{
#ifdef USE_ANGELSCRIPT
    // check if this box is active anymore
    if (!eventsources[cbox->eventsourcenum].es_enabled)
        return;

    if (node)
    {
        // An actor is activating the eventbox
        // Duplicate invocation is prevented by `Actor::m_active_eventboxes` cache.
        App::GetScriptEngine()->envokeCallback(eventsources[cbox->eventsourcenum].es_script_handler, &eventsources[cbox->eventsourcenum], node->pos);
    }
    else
    {
        // A character is activating the eventbox
        // this prevents that the same callback gets called at 2k FPS all the time, serious hit on FPS ...
        if (std::find(std::begin(m_last_called_cboxes), std::end(m_last_called_cboxes), cbox) == m_last_called_cboxes.end())
        {
            App::GetScriptEngine()->envokeCallback(eventsources[cbox->eventsourcenum].es_script_handler, &eventsources[cbox->eventsourcenum]);
            m_last_called_cboxes.push_back(cbox);
        }
    }
#endif //USE_ANGELSCRIPT
}

std::pair<bool, Ogre::Real> Collisions::intersectsTris(Ogre::Ray ray)
{
    return CollisionWorldStorage::intersectsTris(
        ray.getOrigin(), ray.getDirection());
}

std::pair<bool, Ogre::Real> Collisions::intersectsTerrain(Ogre::Ray ray)
{
    const TerrainHeightCallback callback = [] (void* context, float x, float z)
    {
        return static_cast<Terrain*>(context)->getHeightAt(x, z);
    };
    Terrain* terrain = App::GetGameContext()->GetTerrain().GetRef();
    return CollisionWorldStorage::intersectsTerrain(ray.getOrigin(),
        ray.getDirection(), callback, terrain);
}

float Collisions::getSurfaceHeight(float x, float z)
{
    return getSurfaceHeightBelow(x, z, std::numeric_limits<float>::max());
}

float Collisions::getSurfaceHeightBelow(float x, float z, float height)
{
    const float terrain_height =
        App::GetGameContext()->GetTerrain()->getHeightAt(x, z);
    return CollisionWorldStorage::getSurfaceHeightBelow(
        x, z, height, terrain_height);
}

bool Collisions::collisionCorrect(Vector3 *refpos, bool envokeScriptCallbacks)
{
    const CollisionBoxCallback callback = [] (void* context, collision_box_t* box)
    {
        static_cast<Collisions*>(context)->envokeScriptCallback(box);
    };
    return CollisionWorldStorage::collisionCorrect(refpos,
        envokeScriptCallbacks, callback, this, forcecam, forcecampos);
}

bool Collisions::permitEvent(Actor* b, CollisionEventFilter filter)
{
    return CollisionWorldStorage::permitEvent(
        b != nullptr, b != nullptr ? b->ar_driveable : NOT_DRIVEABLE, filter);
}

bool Collisions::nodeCollision(node_t *node, float dt)
{
    return CollisionWorldStorage::nodeCollision(
        node, dt, defaultgm, forcecam, forcecampos);
}

void Collisions::findPotentialEventBoxes(Actor* actor, CollisionBoxPtrVec& out_boxes)
{
    CollisionWorldStorage::findPotentialEventBoxes(
        actor->ar_evboxes_bounding_box, true, actor->ar_driveable, out_boxes);
}

Vector3 Collisions::getPosition(const Ogre::String &inst, const Ogre::String &box)
{
    for (int i=0; i<free_eventsource; i++)
    {
        if (inst == eventsources[i].es_instance_name && box == eventsources[i].es_box_name)
        {
            return m_collision_boxes[eventsources[i].es_cbox].center+m_collision_boxes[eventsources[i].es_cbox].rot*m_collision_boxes[eventsources[i].es_cbox].selfcenter;
        }
    }
    return Vector3::ZERO;
}

Quaternion Collisions::getDirection(const Ogre::String &inst, const Ogre::String &box)
{
    for (int i=0; i<free_eventsource; i++)
    {
        if (inst == eventsources[i].es_instance_name && box == eventsources[i].es_box_name)
        {
            return m_collision_boxes[eventsources[i].es_cbox].rot*eventsources[i].es_direction;
        }
    }
    return Quaternion::ZERO;
}

bool Collisions::groundCollision(node_t *node, float dt)
{
    Real v = App::GetGameContext()->GetTerrain()->getHeightAt(node->AbsPosition.x, node->AbsPosition.z);
    if (v > node->AbsPosition.y)
    {
        ground_model_t* ogm = landuse ? landuse->getGroundModelAt(node->AbsPosition.x, node->AbsPosition.z) : nullptr;
        // when landuse fails or we don't have it, use the default value
        if (!ogm) ogm = defaultgroundgm;
        Ogre::Vector3 normal = App::GetGameContext()->GetTerrain()->GetNormalAt(node->AbsPosition.x, v, node->AbsPosition.z);
        node->Forces += primitiveCollision(node, node->Velocity, node->mass, normal, dt, ogm, v - node->AbsPosition.y);
        node->nd_last_collision_gm = ogm;
        return true;
    }
    return false;
}

// >> RoR::primitiveCollision moved to PrimitiveCollision.cpp (V-71): pure math,
//    compiled into both the application and the standalone solver.

void Collisions::createCollisionDebugVisualization(Ogre::SceneNode* root_node, Ogre::AxisAlignedBox const& area_limit, std::vector<Ogre::SceneNode*>& out_nodes)
{
    LOG("COLL: Creating collision debug visualization ...");



    for (int x=0; x<(int)(m_terrain_size.x); x+=(int)CELL_SIZE)
    {
        for (int z=0; z<(int)(m_terrain_size.z); z+=(int)CELL_SIZE)
        {

            if (!area_limit.contains(Ogre::Vector3(x, 0.f, z)))
                continue;

            int cellx = (int)(x/(float)CELL_SIZE);
            int cellz = (int)(z/(float)CELL_SIZE);
            const int hash = hash_find(cellx, cellz);

            bool used = std::find_if(hashtable[hash].begin(), hashtable[hash].end(), [&](hash_coll_element_t const &c) {
                    return c.cell_id == (cellx << 16) + cellz;
            }) != hashtable[hash].end();

            if (used)
            {
                float groundheight = -9999;
                float x2 = x+CELL_SIZE;
                float z2 = z+CELL_SIZE;

                // find a good ground height for all corners of the cell ...
                groundheight = std::max(groundheight, App::GetGameContext()->GetTerrain()->getHeightAt(x, z));
                groundheight = std::max(groundheight, App::GetGameContext()->GetTerrain()->getHeightAt(x2, z));
                groundheight = std::max(groundheight, App::GetGameContext()->GetTerrain()->getHeightAt(x, z2));
                groundheight = std::max(groundheight, App::GetGameContext()->GetTerrain()->getHeightAt(x2, z2));
                groundheight += 0.1; // 10 cm hover

                float percentd = static_cast<float>(hashtable[hash].size()) / static_cast<float>(CELL_BLOCKSIZE);
                if (percentd > 1) percentd = 1;

                // see `RoR::GUI::CollisionsDebug::GenerateCellDebugMaterials()`
                String matName = "mat-coll-dbg-"+TOSTRING((int)(percentd*100));
                String cell_name="("+TOSTRING(cellx)+","+ TOSTRING(cellz)+")";

                ManualObject *mo =  App::GetGfxScene()->GetSceneManager()->createManualObject("collisionDebugVisualization"+cell_name);
                SceneNode *mo_node = root_node->createChildSceneNode("collisionDebugVisualization_node"+cell_name);

                mo->begin(matName, Ogre::RenderOperation::OT_TRIANGLE_LIST);

                // 1st tri
                mo->position(-CELL_SIZE/(float)2.0, 0, -CELL_SIZE/(float)2.0);
                mo->textureCoord(0,0);

                mo->position(CELL_SIZE/(float)2.0, 0, CELL_SIZE/(float)2.0);
                mo->textureCoord(1,1);

                mo->position(CELL_SIZE/(float)2.0, 0, -CELL_SIZE/(float)2.0);
                mo->textureCoord(1,0);

                // 2nd tri
                mo->position(-CELL_SIZE/(float)2.0, 0, CELL_SIZE/(float)2.0);
                mo->textureCoord(0,1);

                mo->position(CELL_SIZE/(float)2.0, 0, CELL_SIZE/(float)2.0);
                mo->textureCoord(1,1);

                mo->position(-CELL_SIZE/(float)2.0, 0, -CELL_SIZE/(float)2.0);
                mo->textureCoord(0,0);

                mo->end();
                mo->setBoundingBox(AxisAlignedBox(0, 0, 0, CELL_SIZE, 1, CELL_SIZE));
                mo->setRenderingDistance(200.f);
                mo_node->attachObject(mo);

#if 0
                // setup the label
                String labelName = "label_"+cell_name;
                String labelCaption = cell_name+" "+TOSTRING(percent*100,2) + "% usage ("+TOSTRING(cc)+"/"+TOSTRING(CELL_BLOCKSIZE)+") DEEP: " + TOSTRING(deep);
                MovableText *mt = new MovableText(labelName, labelCaption);
                mt->setTextAlignment(MovableText::H_CENTER, MovableText::V_ABOVE);
                mt->setFontName("CyberbitEnglish");
                mt->setAdditionalHeight(1);
                mt->setCharacterHeight(0.3);
                mt->setColor(ColourValue::White);
                mo_node->attachObject(mt);
#endif

                mo_node->setVisible(true);
                mo_node->setPosition(Vector3(x+CELL_SIZE/(float)2.0, groundheight, z+CELL_SIZE/(float)2.0));

                out_nodes.push_back(mo_node);
            }
        }
    }
}

void Collisions::addCollisionMesh(Ogre::String const& srcname, Ogre::String const& meshname, Ogre::Vector3 const& pos, Ogre::Quaternion const& q, Ogre::Vector3 const& scale, ground_model_t *gm, std::vector<int> *collTris)
{
    Entity *ent = App::GetGfxScene()->GetSceneManager()->createEntity(meshname);
    ent->setMaterialName("tracks/debug/collision/mesh");

    if (!gm)
    {
        gm = getGroundModelByString("concrete");
    }

    // Analyze the mesh
    size_t vertex_count,index_count;
    Vector3* vertices;
    unsigned* indices;

    getMeshInformation(ent->getMesh().get(),vertex_count,vertices,index_count,indices, pos, q, scale);

    // Hand the decoded flat mesh to renderer-independent collision storage.
    collision_mesh_t rec;
    rec.mesh_name = meshname;
    rec.source_name = srcname;
    rec.position = pos;
    rec.orientation = q;
    rec.scale = scale;
    rec.ground_model = gm;
    const Ogre::AxisAlignedBox& mesh_bounds = ent->getMesh()->getBounds();
    rec.bounding_box = SimAxisAlignedBox(
        ToVec3(mesh_bounds.getMinimum()), ToVec3(mesh_bounds.getMaximum()));
    CollisionWorldStorage::addCollisionMeshData(
        rec, vertices, vertex_count, indices, index_count, collTris);

    // Clean up
    delete[] vertices;
    delete[] indices;
    App::GetGfxScene()->GetSceneManager()->destroyEntity(ent);
}

void Collisions::registerCollisionMesh(Ogre::String const& srcname, Ogre::String const& meshname, Ogre::Vector3 const& pos, AxisAlignedBox bounding_box, ground_model_t* gm, int ctri_start, int ctri_count)
{
    // Submit the mesh record
    collision_mesh_t rec;
    rec.mesh_name = meshname;
    rec.source_name = srcname;
    rec.position = pos;
    rec.ground_model = gm;
    rec.collision_tri_start = ctri_start;
    rec.collision_tri_count = ctri_count;
    rec.bounding_box = SimAxisAlignedBox(
        ToVec3(bounding_box.getMinimum()), ToVec3(bounding_box.getMaximum()));
    CollisionWorldStorage::registerCollisionMeshData(rec);
}

void Collisions::getMeshInformation(Mesh* mesh,size_t &vertex_count,Ogre::Vector3* &vertices,
    size_t &index_count, unsigned* &indices, const Ogre::Vector3 &position,
    const Ogre::Quaternion &orient, const Ogre::Vector3 &scale)
{
    vertex_count = index_count = 0;

    bool added_shared = false;
    size_t current_offset = vertex_count;
    size_t shared_offset = vertex_count;
    size_t next_offset = vertex_count;
    size_t index_offset = index_count;
    //size_t prev_vert = vertex_count;
    //size_t prev_ind = index_count;

    // Calculate how many vertices and indices we're going to need
    for (int i = 0;i < mesh->getNumSubMeshes();i++)
    {
        SubMesh* submesh = mesh->getSubMesh(i);

        // We only need to add the shared vertices once
        if (submesh->useSharedVertices)
        {
            if (!added_shared)
            {
                VertexData* vertex_data = mesh->sharedVertexData;
                vertex_count += vertex_data->vertexCount;
                added_shared = true;
            }
        } else
        {
            VertexData* vertex_data = submesh->vertexData;
            vertex_count += vertex_data->vertexCount;
        }

        // Add the indices
        Ogre::IndexData* index_data = submesh->indexData;
        index_count += index_data->indexCount;
    }

    // Allocate space for the vertices and indices
    vertices = new Vector3[vertex_count];
    indices = new unsigned[index_count];

    added_shared = false;

    // Run through the sub-meshes again, adding the data into the arrays
    for (int i = 0;i < mesh->getNumSubMeshes();i++)
    {
        SubMesh* submesh = mesh->getSubMesh(i);

        Ogre::VertexData* vertex_data = submesh->useSharedVertices ? mesh->sharedVertexData : submesh->vertexData;
        if ((!submesh->useSharedVertices)||(submesh->useSharedVertices && !added_shared))
        {
            if (submesh->useSharedVertices)
            {
                added_shared = true;
                shared_offset = current_offset;
            }

            const Ogre::VertexElement* posElem = vertex_data->vertexDeclaration->findElementBySemantic(Ogre::VES_POSITION);
            Ogre::HardwareVertexBufferSharedPtr vbuf = vertex_data->vertexBufferBinding->getBuffer(posElem->getSource());
            unsigned char* vertex = static_cast<unsigned char*>(vbuf->lock(Ogre::HardwareBuffer::HBL_READ_ONLY));
            Ogre::Real* pReal;

            for (size_t j = 0; j < vertex_data->vertexCount; ++j, vertex += vbuf->getVertexSize())
            {
                posElem->baseVertexPointerToElement(vertex, &pReal);

                Vector3 pt;

                pt.x = (*pReal++);
                pt.y = (*pReal++);
                pt.z = (*pReal++);

                pt = (orient * (pt * scale)) + position;

                vertices[current_offset + j].x = pt.x;
                vertices[current_offset + j].y = pt.y;
                vertices[current_offset + j].z = pt.z;
            }
            vbuf->unlock();
            next_offset += vertex_data->vertexCount;
        }

        Ogre::IndexData* index_data = submesh->indexData;

        size_t numTris = index_data->indexCount / 3;
        unsigned short* pShort = 0;
        unsigned int* pInt = 0;
        Ogre::HardwareIndexBufferSharedPtr ibuf = index_data->indexBuffer;

        bool use32bitindexes = (ibuf->getType() == Ogre::HardwareIndexBuffer::IT_32BIT);

        if (use32bitindexes)
            pInt = static_cast<unsigned int*>(ibuf->lock(Ogre::HardwareBuffer::HBL_READ_ONLY));
        else
            pShort = static_cast<unsigned short*>(ibuf->lock(Ogre::HardwareBuffer::HBL_READ_ONLY));

        for (size_t k = 0; k < numTris; ++k)
        {
            size_t offset = (submesh->useSharedVertices)?shared_offset:current_offset;

            unsigned int vindex = use32bitindexes? *pInt++ : *pShort++;
            indices[index_offset + 0] = vindex + (unsigned int)offset;
            vindex = use32bitindexes? *pInt++ : *pShort++;
            indices[index_offset + 1] = vindex + (unsigned int)offset;
            vindex = use32bitindexes? *pInt++ : *pShort++;
            indices[index_offset + 2] = vindex + (unsigned int)offset;

            index_offset += 3;
        }
        ibuf->unlock();
        current_offset = next_offset;
    }
}

void Collisions::finishLoadingTerrain()
{
}
