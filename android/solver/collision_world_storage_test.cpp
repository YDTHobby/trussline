/*
    This source file is part of Rigs of Rods

    Rigs of Rods is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.
*/

#include "CollisionWorldStorage.h"

#include <cstdio>
#include <limits>
#include <memory>
#include <new>

namespace
{

class StorageProbe : public RoR::CollisionWorldStorage
{
public:
    static void CountCorrectionCallback(void* context, RoR::collision_box_t*)
    {
        ++(*static_cast<int*>(context));
    }

    static float SampleFlatTerrain(void* context, float, float)
    {
        return *static_cast<float*>(context);
    }

    bool Run()
    {
        if (CELL_BLOCKSIZE != 126 || LATEST_GROUND_MODEL_VERSION != 3 ||
            MAX_EVENT_SOURCE != 500 || HASH_POWER != 20 ||
            HASH_SIZE != (1 << 20) || CELL_SIZE != 2 ||
            MAXIMUM_CELL != 0x7FFF)
        {
            return false;
        }

        if (free_eventsource != 0 || landuse != nullptr ||
            collision_version != 0 || hashmask != 0xFFFFFu)
        {
            return false;
        }

        RoR::collision_box_t box = {};
        box.enabled = true;
        box.eventsourcenum = 0;
        box.event_filter = RoR::EVENT_ALL;
        box.lo = RoR::SimVec3(-1.0f, -1.0f, -1.0f);
        box.hi = RoR::SimVec3(1.0f, 1.0f, 1.0f);
        box.relo = box.lo;
        box.rehi = box.hi;
        box.camforced = true;
        box.campos = RoR::SimVec3(7.0f, 8.0f, 9.0f);
        m_collision_boxes.push_back(box);

        RoR::collision_box_t rotated_box = {};
        rotated_box.enabled = true;
        rotated_box.eventsourcenum = -1;
        rotated_box.refined = true;
        rotated_box.lo = RoR::SimVec3(-1.415f, -1.415f, -1.0f);
        rotated_box.hi = RoR::SimVec3(1.415f, 1.415f, 1.0f);
        rotated_box.relo = RoR::SimVec3(-1.0f, -1.0f, -1.0f);
        rotated_box.rehi = RoR::SimVec3(1.0f, 1.0f, 1.0f);
        rotated_box.rot = RoR::SimQuat(0.9238795f, 0.0f, 0.0f, 0.3826834f);
        rotated_box.unrot = RoR::SimQuat(0.9238795f, 0.0f, 0.0f, -0.3826834f);
        m_collision_boxes.push_back(rotated_box);
        m_last_called_cboxes.push_back(&m_collision_boxes.front());

        const int cell_x = 0x12;
        const int cell_z = 0x34;
        const unsigned int cell_id = (cell_x << 16) + cell_z;
        const int hash_bucket = hash_find(cell_x, cell_z);
        if (hash_bucket < 0 || hash_bucket >= HASH_SIZE ||
            hashtable_height[hash_bucket] != std::numeric_limits<float>::min())
        {
            return false;
        }
        hash_add(cell_x, cell_z, 0, 12.5f);
        hash_add(cell_x, cell_z,
            hash_coll_element_t::ELEMENT_TRI_BASE_INDEX + 4, 10.0f);

        RoR::ground_model_t ground = {};
        ground.va = 3.0f;
        ground.ms = 1.2f;
        ground.mc = 0.75f;
        ground.t2 = 0.01f;
        ground.vs = 6.0f;
        ground.alpha = 2.0f;
        ground.strength = 1.0f;
        ground_models["standalone"] = ground;

        const int node_cell_hash = hash_find(0, 0);
        hash_add(0, 0, 0, 1.0f);
        RoR::node_t contact_node = {};
        contact_node.AbsPosition = RoR::SimVec3(0.0f, 0.9f, 0.0f);
        contact_node.Velocity = RoR::SimVec3(0.0f, -1.0f, 0.0f);
        contact_node.Forces = RoR::SimVec3(0.0f, -98.1f, 0.0f);
        contact_node.mass = 10.0f;
        contact_node.friction_coef = 1.0f;
        contact_node.surface_coef = 1.0f;
        contact_node.volume_coef = 1.0f;
        bool force_camera = false;
        RoR::SimVec3 force_camera_position;
        const bool node_box_contact = nodeCollisionBoxes(&contact_node, 0.0005f,
            &ground_models["standalone"], force_camera, force_camera_position);

        RoR::collision_mesh_t mesh;
        mesh.mesh_name = "standalone.mesh";
        mesh.source_name = "standalone.tobj";
        mesh.position = RoR::SimVec3(1.0f, 2.0f, 3.0f);
        mesh.bounding_box = RoR::SimAxisAlignedBox(
            RoR::Vec3(-1.0f, -2.0f, -3.0f), RoR::Vec3(4.0f, 5.0f, 6.0f));
        mesh.ground_model = &ground_models["standalone"];
        const RoR::SimVec3 mesh_vertices[] = {
            RoR::SimVec3(0.0f, 0.0f, 0.0f),
            RoR::SimVec3(0.0f, 0.0f, 1.0f),
            RoR::SimVec3(1.0f, 0.0f, 0.0f)};
        const unsigned mesh_indices[] = {0, 1, 2};
        std::vector<int> generated_triangles;
        addCollisionMeshData(mesh, mesh_vertices, 3, mesh_indices, 3,
            &generated_triangles);

        RoR::node_t triangle_contact_node = {};
        triangle_contact_node.AbsPosition = RoR::SimVec3(0.25f, -0.05f, 0.25f);
        triangle_contact_node.Velocity = RoR::SimVec3(0.0f, -1.0f, 0.0f);
        triangle_contact_node.Forces = RoR::SimVec3(0.0f, -98.1f, 0.0f);
        triangle_contact_node.mass = 10.0f;
        triangle_contact_node.friction_coef = 1.0f;
        triangle_contact_node.surface_coef = 1.0f;
        triangle_contact_node.volume_coef = 1.0f;
        const bool triangle_contact = nodeCollisionTriangles(
            &triangle_contact_node, 0.0005f);

        int correction_callbacks = 0;
        bool correction_force_camera = false;
        RoR::SimVec3 correction_camera_position;
        RoR::SimVec3 box_correction_position(0.9f, 0.0f, 0.0f);
        const bool box_corrected = collisionCorrect(&box_correction_position, true,
            &StorageProbe::CountCorrectionCallback, &correction_callbacks,
            correction_force_camera, correction_camera_position);

        m_collision_boxes[0].enabled = false;
        m_collision_boxes[1].enabled = false;
        RoR::SimVec3 triangle_correction_position(0.25f, -0.05f, 0.25f);
        const bool triangle_corrected = collisionCorrect(&triangle_correction_position, true,
            &StorageProbe::CountCorrectionCallback, &correction_callbacks,
            correction_force_camera, correction_camera_position);
        m_collision_boxes[0].enabled = true;
        m_collision_boxes[1].enabled = true;

        const std::pair<bool, float> triangle_ray_hit = intersectsTris(
            RoR::SimVec3(0.25f, 1.0f, 0.25f),
            RoR::SimVec3(0.0f, -2.0f, 0.0f));
        const std::pair<bool, float> triangle_ray_miss = intersectsTris(
            RoR::SimVec3(1.5f, 1.0f, 1.5f),
            RoR::SimVec3(0.0f, -2.0f, 0.0f));

        const float box_surface_height = getSurfaceHeightBelow(
            0.0f, 0.0f, std::numeric_limits<float>::max(), -2.0f);
        m_collision_boxes[0].enabled = false;
        m_collision_boxes[1].enabled = false;
        const float triangle_surface_height = getSurfaceHeightBelow(
            0.25f, 0.25f, std::numeric_limits<float>::max(), -2.0f);
        const float cutoff_surface_height = getSurfaceHeightBelow(
            0.25f, 0.25f, 0.0f, -2.0f);
        m_collision_boxes[0].enabled = true;
        m_collision_boxes[1].enabled = true;

        float terrain_ray_height = 0.55f;
        const std::pair<bool, float> terrain_ray_hit = intersectsTerrain(
            RoR::SimVec3(0.0f, 1.0f, 0.0f),
            RoR::SimVec3(0.0f, -2.0f, 0.0f),
            &StorageProbe::SampleFlatTerrain, &terrain_ray_height);
        terrain_ray_height = -100.0f;
        const std::pair<bool, float> terrain_ray_miss = intersectsTerrain(
            RoR::SimVec3(0.0f, 1.0f, 0.0f),
            RoR::SimVec3(0.0f, -2.0f, 0.0f),
            &StorageProbe::SampleFlatTerrain, &terrain_ray_height);

        eventsources[0].es_instance_name = "test-instance";
        eventsources[0].es_box_name = "test-box";
        eventsources[0].es_cbox = 0;
        eventsources[0].es_enabled = true;
        free_eventsource = 1;
        collision_version = LATEST_GROUND_MODEL_VERSION;

        RoR::CollisionBoxPtrVec potential_boxes;
        const RoR::SimAxisAlignedBox event_query_bounds(
            RoR::Vec3(36.1f, -1.0f, 104.1f), RoR::Vec3(37.9f, 1.0f, 105.9f));
        findPotentialEventBoxes(event_query_bounds, true, RoR::TRUCK, potential_boxes);

        if (getGroundModelByString("standalone") != &ground_models["standalone"] ||
            getGroundModelByString("missing") != nullptr ||
            getBox("test-instance", "test-box") != &m_collision_boxes[0] ||
            getBox("test-instance", "missing") != nullptr ||
            &getEventSource(0) != &eventsources[0] ||
            !isInside(RoR::SimVec3(0.0f, 0.0f, 0.0f), "test-instance", "test-box") ||
            isInside(RoR::SimVec3(1.0f, 0.0f, 0.0f), &m_collision_boxes[0]) ||
            !isInside(RoR::SimVec3(1.25f, 0.0f, 0.0f), &m_collision_boxes[0], 0.5f) ||
            !isInside(RoR::SimVec3(0.5f, 0.0f, 0.0f), &m_collision_boxes[1]) ||
            isInside(RoR::SimVec3(1.3f, 1.3f, 0.0f), &m_collision_boxes[1]) ||
            isInside(RoR::SimVec3(), static_cast<RoR::collision_box_t*>(nullptr)) ||
            !permitEvent(true, RoR::TRUCK, RoR::EVENT_ALL) ||
            !permitEvent(false, RoR::NOT_DRIVEABLE, RoR::EVENT_AVATAR) ||
            permitEvent(true, RoR::TRUCK, RoR::EVENT_AVATAR) ||
            !permitEvent(true, RoR::TRUCK, RoR::EVENT_TRUCK) ||
            !permitEvent(true, RoR::TRUCK, RoR::EVENT_TRUCK_WHEELS) ||
            !permitEvent(true, RoR::AIRPLANE, RoR::EVENT_AIRPLANE) ||
            !permitEvent(true, RoR::BOAT, RoR::EVENT_BOAT) ||
            permitEvent(true, RoR::TRUCK, RoR::EVENT_NONE) ||
            potential_boxes.size() != 1 || potential_boxes[0] != &m_collision_boxes[0] ||
            GetCellSize() != 2 || getCollisionBoxes().size() != 2 ||
            getCollisionMeshes().size() != 1 || getCollisionTriangles().size() != 1 ||
            getCollisionTriangleTransforms().size() != 1 ||
            getGroundModels()->size() != 1)
        {
            return false;
        }

        if (!node_box_contact || contact_node.Forces.y <= 0.0f ||
            contact_node.nd_last_collision_gm != &ground_models["standalone"] ||
            !force_camera || force_camera_position.x != 7.0f ||
            force_camera_position.y != 8.0f || force_camera_position.z != 9.0f ||
            hashtable[node_cell_hash].empty())
        {
            return false;
        }

        if (!triangle_contact || triangle_contact_node.Forces.y <= 0.0f ||
            triangle_contact_node.nd_last_collision_gm != &ground_models["standalone"])
        {
            return false;
        }

        if (!box_corrected || box_correction_position.x != 1.0f ||
            correction_callbacks != 1 || !correction_force_camera ||
            correction_camera_position.x != 7.0f ||
            !triangle_corrected || triangle_correction_position.y != 0.0f ||
            !triangle_ray_hit.first || triangle_ray_hit.second != 0.5f ||
            triangle_ray_miss.first || triangle_ray_miss.second != 0.0f ||
            box_surface_height != 1.0f || triangle_surface_height != 0.0f ||
            cutoff_surface_height != -2.0f ||
            !terrain_ray_hit.first || terrain_ray_hit.second <= 0.0f ||
            terrain_ray_hit.second >= 1.0f || terrain_ray_miss.first ||
            terrain_ray_miss.second != 0.0f ||
            !m_last_called_cboxes.empty())
        {
            return false;
        }

        removeCollisionBox(-1);
        removeCollisionBox(2);
        removeCollisionTri(-1);
        removeCollisionTri(1);
        removeCollisionBox(0);
        removeCollisionTri(0);
        clearEventCache();
        potential_boxes.clear();
        findPotentialEventBoxes(event_query_bounds, true, RoR::TRUCK, potential_boxes);

        return m_collision_boxes.size() == 2 &&
            m_last_called_cboxes.empty() &&
            !m_collision_boxes[0].enabled &&
            m_collision_boxes[1].enabled &&
            hash_find(cell_x, cell_z) == hash_bucket &&
            hashtable[hash_bucket].size() == (node_cell_hash == hash_bucket ? 4 : 2) &&
            hashtable[hash_bucket][0].cell_id == cell_id &&
            hashtable[hash_bucket][0].IsCollisionBox() &&
            hashtable[hash_bucket][1].IsCollisionTri() &&
            hashtable_height[hash_bucket] == 12.5f &&
            ground_models.size() == 1 &&
            ground_models["standalone"].strength == 1.0f &&
            m_collision_meshes.size() == 1 &&
            m_collision_meshes[0].mesh_name == "standalone.mesh" &&
            m_collision_meshes[0].position.x == 1.0f &&
            m_collision_meshes[0].bounding_box.contains(RoR::Vec3(0.0f, 0.0f, 0.0f)) &&
            m_collision_meshes[0].ground_model == &ground_models["standalone"] &&
            m_collision_meshes[0].collision_tri_start == 0 &&
            m_collision_meshes[0].collision_tri_count == 1 &&
            m_collision_meshes[0].num_verts == 3 &&
            m_collision_meshes[0].num_indices == 3 &&
            generated_triangles.size() == 1 &&
            generated_triangles[0] == 0 &&
            m_collision_tris.size() == 1 &&
            m_collision_tri_transforms.size() == 1 &&
            !m_collision_tris[0].enabled &&
            m_collision_tris[0].b.z == 1.0f &&
            m_collision_tris[0].aab.contains(RoR::Vec3(0.5f, 0.0f, 0.5f)) &&
            m_collision_tris[0].gm == &ground_models["standalone"] &&
            m_collision_aab.contains(RoR::Vec3(0.5f, 0.0f, 0.5f)) &&
            !eventsources[0].es_enabled &&
            eventsources[0].es_cbox == 0 &&
            potential_boxes.empty() &&
            free_eventsource == 1 &&
            collision_version == 3 &&
            hashmask == 0xFFFFFu;
    }
};

} // namespace

int main()
{
    // The production hash owns 2^20 vector buckets, so keep the probe off the
    // comparatively small Android thread stack.
    std::unique_ptr<StorageProbe> storage(new (std::nothrow) StorageProbe());
    if (!storage || !storage->Run())
    {
        std::fputs("collision-world storage test: FAIL\n", stderr);
        return 1;
    }

    std::puts("collision-world storage test: PASS (boxes=2 tris=1 meshes=1 hash_entries=4 events=1 grounds=1 queries=9 filters=8 potentials=2 box_contacts=1 triangle_contacts=1 corrections=2 callbacks=1 ray_hits=1 terrain_ray_hits=1 surface_queries=3 removals=2)");
    return 0;
}
