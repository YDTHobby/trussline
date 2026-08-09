/*
    This source file is part of Rigs of Rods
    Copyright 2005-2012 Pierre-Michel Ricordel
    Copyright 2007-2012 Thomas Fischer
    Copyright 2009      Lefteris Stamatogiannakis
    Copyright 2013-2022 Petr Ohlidal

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

#include "CollisionWorldStorage.h"
#include "DynamicCollisions.h" // primitiveCollision() declaration

#include <cassert>
#include <mutex>
#include <Ogre.h>
#include <string>

namespace RoR {

/// @addtogroup Physics
/// @{

/// @addtogroup Collisions
/// @{

// `eventsource_t` moved to SimData.h (next to `collision_box_t`, which
// references it by index) so the physics loop's event-box code needs no
// collision-world header.

class Collisions : public CollisionWorldStorage
{
public:
    enum SurfaceType
    {
        FX_NONE,
        FX_HARD, // hard surface: rubber burning and sparks
        FX_DUSTY, // dusty surface (with dust colour)
        FX_CLUMPY, // throws clumps (e.g. snow, grass) with colour
        FX_PARTICLE
    };

    Collisions(Ogre::Vector3 terrn_size);
    ~Collisions();

private:
    bool permitEvent(Actor* actor, CollisionEventFilter filter);

    const Ogre::Vector3 m_terrain_size;

    void parseGroundConfig(Ogre::ConfigFile* cfg, Ogre::String groundModel = "");

public:
    bool forcecam;
    Ogre::Vector3 forcecampos;
    ground_model_t *defaultgm, *defaultgroundgm;

    Ogre::Vector3 getPosition(const Ogre::String& inst, const Ogre::String& box);
    Ogre::Quaternion getDirection(const Ogre::String& inst, const Ogre::String& box);

    std::pair<bool, Ogre::Real> intersectsTris(Ogre::Ray ray);

    /**
     * Checks whether a Ray intersects the terrain. Intersection tests are only performed for the length of the direction vector of the ray.
     * @param ray The ray that is checked for an intersection with the terrain.
     * @return Pair of whether an intersection was found and the distance to the point of the intersection. The distance is measured in the ray's direction vector's unit and cannot be larger than 1.0.
     */
    std::pair<bool, Ogre::Real> intersectsTerrain(Ogre::Ray ray);

    float getSurfaceHeight(float x, float z);
    float getSurfaceHeightBelow(float x, float z, float height);
    bool collisionCorrect(Ogre::Vector3* refpos, bool envokeScriptCallbacks = true);
    bool groundCollision(node_t* node, float dt);
    bool nodeCollision(node_t* node, float dt);
    void envokeScriptCallback(collision_box_t* cbox, node_t* node = 0); // Only invoke on main thread! Oterwise use `MSG_SIM_SCRIPT_CALLBACK_QUEUED`
    void findPotentialEventBoxes(Actor* actor, CollisionBoxPtrVec& out_boxes);

    void finishLoadingTerrain();

    int addCollisionBox(bool rotating, bool virt, Ogre::Vector3 pos, Ogre::Vector3 rot, Ogre::Vector3 l, Ogre::Vector3 h, Ogre::Vector3 sr, const Ogre::String& eventname, const Ogre::String& instancename, const Ogre::String& reverb_preset_name, bool forcecam, Ogre::Vector3 campos, Ogre::Vector3 sc = Ogre::Vector3::UNIT_SCALE, Ogre::Vector3 dr = Ogre::Vector3::ZERO, CollisionEventFilter event_filter = EVENT_ALL, int scripthandler = -1);
    void addCollisionMesh(Ogre::String const& srcname, Ogre::String const& meshname, Ogre::Vector3 const& pos, Ogre::Quaternion const& q, Ogre::Vector3 const& scale, ground_model_t* gm = 0, std::vector<int>* collTris = 0); //!< generate collision tris from existing mesh resource
    void registerCollisionMesh(Ogre::String const& srcname, Ogre::String const& meshname, Ogre::Vector3 const& pos, Ogre::AxisAlignedBox bounding_box, ground_model_t* gm, int ctri_start, int ctri_count); //!< Mark already generated collision tris as belonging to (virtual) mesh.
    void createCollisionDebugVisualization(Ogre::SceneNode* root_node, Ogre::AxisAlignedBox const& area_limit, std::vector<Ogre::SceneNode*>& out_nodes);
    Ogre::AxisAlignedBox getCollisionAAB();

    // ground models things
    int loadDefaultModels();
    int loadGroundModelsConfigFile(Ogre::String filename);
    void setupLandUse(const char* configfile);

    void getMeshInformation(Ogre::Mesh* mesh, size_t& vertex_count, Ogre::Vector3* & vertices,
        size_t& index_count, unsigned* & indices,
        const Ogre::Vector3& position = Ogre::Vector3::ZERO,
        const Ogre::Quaternion& orient = Ogre::Quaternion::IDENTITY, const Ogre::Vector3& scale = Ogre::Vector3::UNIT_SCALE);

};

// primitiveCollision() is declared in DynamicCollisions.h (its main consumer,
// which must stay free of this OGRE-heavy header); the shared implementation
// lives in PrimitiveCollision.cpp.

/// @} // addtogroup Collisions
/// @} // addtogroup Physics

} // namespace RoR
