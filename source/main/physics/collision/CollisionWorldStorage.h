/*
    This source file is part of Rigs of Rods

    Rigs of Rods is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.
*/

#pragma once

#include "SimData.h"
#include "SimAxisAlignedBox.h"
#include "SimMatrix3.h"

#include <array>
#include <cassert>
#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace RoR
{

class Landusemap;

/// Renderer-independent values for one static collision triangle.
struct collision_tri_t
{
    SimVec3 a;
    SimVec3 b;
    SimVec3 c;
    SimAxisAlignedBox aab;
    ground_model_t* gm = nullptr;
    bool enabled = false;
};
typedef std::vector<collision_tri_t> CollisionTriVec;

/// Same-index coordinate transforms for a static collision triangle. In the
/// application SimMatrix3 is an alias for the exact OGRE matrix type; only the
/// standalone solver uses the audited renderer-independent counterpart.
struct collision_tri_transform_t
{
    SimMatrix3 forward;
    SimMatrix3 reverse;
};
typedef std::vector<collision_tri_transform_t> CollisionTriTransformVec;

/// Diagnostic/source metadata for a group of collision triangles. The record
/// is consumed by the editor/debug UI, but its values and ownership do not
/// require renderer types.
struct collision_mesh_t
{
    std::string mesh_name;
    std::string source_name;
    SimVec3 position = SimVec3(0.0f, 0.0f, 0.0f);
    SimQuat orientation = SimQuat(1.0f, 0.0f, 0.0f, 0.0f);
    SimVec3 scale = SimVec3(0.0f, 0.0f, 0.0f);
    SimAxisAlignedBox bounding_box;
    ground_model_t* ground_model = nullptr;
    int collision_tri_start = -1;
    int collision_tri_count = 0;
    int num_verts = 0;
    int num_indices = 0;
};
typedef std::vector<collision_mesh_t> CollisionMeshVec;

/// Renderer-independent ownership for the static collision world's box,
/// event, spatial-hash, and ground-model state. Collisions remains the
/// application wrapper that builds triangle/mesh data from OGRE resources and
/// performs terrain/script integration; this base owns the solver-side query
/// and physical response algorithms without application-singleton headers.
class CollisionWorldStorage
{
public:
    typedef std::vector<collision_box_t> CollisionBoxVec;
    typedef void (*CollisionBoxCallback)(void* context, collision_box_t* box);
    typedef float (*TerrainHeightCallback)(void* context, float x, float z);

    CollisionWorldStorage();

    // How many elements per cell? Power of two minus two is better.
    static const int CELL_BLOCKSIZE = 126;

    const int GetCellSize() const { return CELL_SIZE; }

    void removeCollisionBox(int number);
    void removeCollisionTri(int number);
    void clearEventCache() { m_last_called_cboxes.clear(); }
    int addCollisionTri(SimVec3 p1, SimVec3 p2, SimVec3 p3,
        ground_model_t* ground_model);
    void addCollisionMeshData(collision_mesh_t mesh, const SimVec3* vertices,
        size_t vertex_count, const unsigned* indices, size_t index_count,
        std::vector<int>* collision_triangles = nullptr);
    void registerCollisionMeshData(const collision_mesh_t& mesh);

    ground_model_t* getGroundModelByString(const std::string name);
    std::map<std::string, ground_model_t>* getGroundModels() { return &ground_models; }

    collision_box_t* getBox(const std::string& inst, const std::string& box);
    bool isInside(SimVec3 pos, const std::string& inst, const std::string& box, float border = 0);
    bool isInside(SimVec3 pos, collision_box_t* cbox, float border = 0);
    bool permitEvent(bool has_actor, ActorType actor_type, CollisionEventFilter filter) const;
    void findPotentialEventBoxes(const SimAxisAlignedBox& actor_aabb, bool has_actor,
        ActorType actor_type, CollisionBoxPtrVec& out_boxes);
    bool nodeCollisionBoxes(node_t* node, float dt, ground_model_t* default_ground_model,
        bool& force_camera, SimVec3& force_camera_position);
    bool nodeCollisionTriangles(node_t* node, float dt);
    bool nodeCollision(node_t* node, float dt, ground_model_t* default_ground_model,
        bool& force_camera, SimVec3& force_camera_position);
    std::pair<bool, float> intersectsTris(const SimVec3& origin,
        const SimVec3& direction);
    std::pair<bool, float> intersectsTerrain(const SimVec3& origin,
        const SimVec3& direction, TerrainHeightCallback callback,
        void* callback_context);
    float getSurfaceHeightBelow(float x, float z, float height,
        float terrain_height);
    bool collisionCorrect(SimVec3* position, bool invoke_script_callbacks,
        CollisionBoxCallback callback, void* callback_context,
        bool& force_camera, SimVec3& force_camera_position);

    eventsource_t& getEventSource(int pos) { assert(pos < free_eventsource); return eventsources[pos]; }
    const CollisionBoxVec& getCollisionBoxes() const { return m_collision_boxes; }
    const CollisionMeshVec& getCollisionMeshes() const { return m_collision_meshes; }
    const CollisionTriVec& getCollisionTriangles() const { return m_collision_tris; }
    const CollisionTriTransformVec& getCollisionTriangleTransforms() const { return m_collision_tri_transforms; }
    const SimAxisAlignedBox& getCollisionBounds() const { return m_collision_aab; }

protected:
    struct hash_coll_element_t
    {
        static const int ELEMENT_TRI_BASE_INDEX = 1000000;

        hash_coll_element_t(unsigned int cell_id_, int value)
            : cell_id(cell_id_), element_index(value)
        {
        }

        bool IsCollisionBox() const { return element_index < ELEMENT_TRI_BASE_INDEX; }
        bool IsCollisionTri() const { return element_index >= ELEMENT_TRI_BASE_INDEX; }

        unsigned int cell_id;
        int element_index;
    };

    static const int LATEST_GROUND_MODEL_VERSION = 3;
    static const int MAX_EVENT_SOURCE = 500;
    static const int HASH_POWER = 20;
    static const int HASH_SIZE = 1 << HASH_POWER;
    static const int CELL_SIZE = 2;
    static const int MAXIMUM_CELL = 0x7FFF;

    void hash_add(int cell_x, int cell_z, int value, float height);
    int hash_find(int cell_x, int cell_z) const;
    unsigned int hashfunc(unsigned int cell_id) const;
    bool nodeCollisionBoxesInCell(node_t* node, float dt,
        ground_model_t* default_ground_model, bool& force_camera,
        SimVec3& force_camera_position, int hash, unsigned int cell_id);
    bool nodeCollisionTrianglesInCell(node_t* node, float dt,
        int hash, unsigned int cell_id);

    CollisionBoxVec m_collision_boxes;
    std::vector<collision_box_t*> m_last_called_cboxes;
    CollisionTriVec m_collision_tris;
    CollisionTriTransformVec m_collision_tri_transforms;
    CollisionMeshVec m_collision_meshes;
    SimAxisAlignedBox m_collision_aab;

    std::array<float, HASH_SIZE> hashtable_height;
    std::vector<hash_coll_element_t> hashtable[HASH_SIZE];

    std::map<std::string, ground_model_t> ground_models;
    eventsource_t eventsources[MAX_EVENT_SOURCE];
    int free_eventsource = 0;

    Landusemap* landuse = nullptr;
    int collision_version = 0;
    unsigned int hashmask = 0;
};

} // namespace RoR
