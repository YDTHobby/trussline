/*
    This source file is part of Rigs of Rods

    Rigs of Rods is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.
*/

#include "CollisionWorldStorage.h"
#include "DynamicCollisions.h"

#include <algorithm>
#include <limits>

namespace
{

// Hash function S-box from the production collision world, originally from
// http://home.comcast.net/~bretm/hash/10.html
const unsigned int HASH_SBOX[] =
{
    0xF53E1837, 0x5F14C86B, 0x9EE3964C, 0xFA796D53,
    0x32223FC3, 0x4D82BC98, 0xA0C7FA62, 0x63E2C982,
    0x24994A5B, 0x1ECE7BEE, 0x292B38EF, 0xD5CD4E56,
    0x514F4303, 0x7BE12B83, 0x7192F195, 0x82DC7300,
    0x084380B4, 0x480B55D3, 0x5F430471, 0x13F75991,
    0x3F9CF22C, 0x2FE0907A, 0xFD8E1E69, 0x7B1D5DE8,
    0xD575A85C, 0xAD01C50A, 0x7EE00737, 0x3CE981E8,
    0x0E447EFA, 0x23089DD6, 0xB59F149F, 0x13600EC7,
    0xE802C8E6, 0x670921E4, 0x7207EFF0, 0xE74761B0,
    0x69035234, 0xBFA40F19, 0xF63651A0, 0x29E64C26,
    0x1F98CCA7, 0xD957007E, 0xE71DDC75, 0x3E729595,
    0x7580B7CC, 0xD7FAF60B, 0x92484323, 0xA44113EB,
    0xE4CBDE08, 0x346827C9, 0x3CF32AFA, 0x0B29BCF1,
    0x6E29F7DF, 0xB01E71CB, 0x3BFBC0D1, 0x62EDC5B8,
    0xB7DE789A, 0xA4748EC9, 0xE17A4C4F, 0x67E5BD03,
    0xF3B33D1A, 0x97D8D3E9, 0x09121BC0, 0x347B2D2C,
    0x79A1913C, 0x504172DE, 0x7F1F8483, 0x13AC3CF6,
    0x7A2094DB, 0xC778FA12, 0xADF7469F, 0x21786B7B,
    0x71A445D0, 0xA8896C1B, 0x656F62FB, 0x83A059B3,
    0x972DFE6E, 0x4122000C, 0x97D9DA19, 0x17D5947B,
    0xB1AFFD0C, 0x6EF83B97, 0xAF7F780B, 0x4613138A,
    0x7C3E73A6, 0xCF15E03D, 0x41576322, 0x672DF292,
    0xB658588D, 0x33EBEFA9, 0x938CBF06, 0x06B67381,
    0x07F192C6, 0x2BDA5855, 0x348EE0E8, 0x19DBB6E3,
    0x3222184B, 0xB69D5DBA, 0x7E760B88, 0xAF4D8154,
    0x007A51AD, 0x35112500, 0xC9CD2D7D, 0x4F4FB761,
    0x694772E3, 0x694C8351, 0x4A7E3AF5, 0x67D65CE1,
    0x9287DE92, 0x2518DB3C, 0x8CB4EC06, 0xD154D38F,
    0xE19A26BB, 0x295EE439, 0xC50A1104, 0x2153C6A7,
    0x82366656, 0x0713BC2F, 0x6462215A, 0x21D9BFCE,
    0xBA8EACE6, 0xAE2DF4C1, 0x2A8D5E80, 0x3F7E52D1,
    0x29359399, 0xFEA1D19C, 0x18879313, 0x455AFA81,
    0xFADFE838, 0x62609838, 0xD1028839, 0x0736E92F,
    0x3BCA22A3, 0x1485B08A, 0x2DA7900B, 0x852C156D,
    0xE8F24803, 0x00078472, 0x13F0D332, 0x2ACFD0CF,
    0x5F747F5C, 0x87BB1E2F, 0xA7EFCB63, 0x23F432F0,
    0xE6CE7C5C, 0x1F954EF6, 0xB609C91B, 0x3B4571BF,
    0xEED17DC0, 0xE556CDA0, 0xA7846A8D, 0xFF105F94,
    0x52B7CCDE, 0x0E33E801, 0x664455EA, 0xF2C70414,
    0x73E7B486, 0x8F830661, 0x8B59E826, 0xBB8AEDCA,
    0xF3D70AB9, 0xD739F2B9, 0x4A04C34A, 0x88D0F089,
    0xE02191A2, 0xD89D9C78, 0x192C2749, 0xFC43A78F,
    0x0AAC88CB, 0x9438D42D, 0x9E280F7A, 0x36063802,
    0x38E8D018, 0x1C42A9CB, 0x92AAFF6C, 0xA24820C5,
    0x007F077F, 0xCE5BC543, 0x69668D58, 0x10D6FF74,
    0xBE00F621, 0x21300BBE, 0x2E9E8F46, 0x5ACEA629,
    0xFA1F86C7, 0x52F206B8, 0x3EDF1A75, 0x6DA8D843,
    0xCF719928, 0x73E3891F, 0xB4B95DD6, 0xB2A42D27,
    0xEDA20BBF, 0x1A58DBDF, 0xA449AD03, 0x6DDEF22B,
    0x900531E6, 0x3D3BFF35, 0x5B24ABA2, 0x472B3E4C,
    0x387F2D75, 0x4D8DBA36, 0x71CB5641, 0xE3473F3F,
    0xF6CD4B7F, 0xBF7D1428, 0x344B64D0, 0xC5CDFCB6,
    0xFE2E0182, 0x2C37A673, 0xDE4EB7A3, 0x63FDC933,
    0x01DC4063, 0x611F3571, 0xD167BFAF, 0x4496596F,
    0x3DEE0689, 0xD8704910, 0x7052A114, 0x068C9EC5,
    0x75D0E766, 0x4D54CC20, 0xB44ECDE2, 0x4ABC653E,
    0x2C550A21, 0x1A52C0DB, 0xCFED03D0, 0x119BAFE2,
    0x876A6133, 0xBC232088, 0x435BA1B2, 0xAE99BBFA,
    0xBB4F08E4, 0xA62B5F49, 0x1DA4B695, 0x336B84DE,
    0xDC813D31, 0x00C134FB, 0x397A98E6, 0x151F0E64,
    0xD9EB3E69, 0xD3C7DF60, 0xD2F2C336, 0x2DDD067B,
    0xBD122835, 0xB0B3BD3A, 0xB0D54E46, 0x8641F1E4,
    0xA0B38F96, 0x51D39199, 0x37A6AD75, 0xDF84EE41,
    0x3C034CBA, 0xACDA62FC, 0x11923B8B, 0x45EF170A,
};

RoR::SimVec3 RotateSimVector(const RoR::SimQuat& rotation, const RoR::SimVec3& value)
{
#if defined(TL_SOLVER_STANDALONE)
    // The application build uses the renderer quaternion-vector operator.
    // Keep the standalone transcription operation-for-operation identical to
    // that implementation's nVidia-SDK sequence.
    const RoR::SimVec3 qvec(rotation.x, rotation.y, rotation.z);
    RoR::SimVec3 uv = qvec.crossProduct(value);
    RoR::SimVec3 uuv = qvec.crossProduct(uv);
    uv *= (2.0f * rotation.w);
    uuv *= 2.0f;
    return value + uv + uuv;
#else
    return rotation * value;
#endif
}

bool IsWithinBroadphase(const RoR::SimVec3& position, const RoR::SimVec3& lo,
    const RoR::SimVec3& hi, float border)
{
#if defined(TL_SOLVER_STANDALONE)
    return position.x + border > lo.x && position.y + border > lo.y && position.z + border > lo.z &&
        position.x - border < hi.x && position.y - border < hi.y && position.z - border < hi.z;
#else
    return position + border > lo && position - border < hi;
#endif
}

bool IsStrictlyWithin(const RoR::SimVec3& position, const RoR::SimVec3& lo,
    const RoR::SimVec3& hi)
{
#if defined(TL_SOLVER_STANDALONE)
    return position.x > lo.x && position.y > lo.y && position.z > lo.z &&
        position.x < hi.x && position.y < hi.y && position.z < hi.z;
#else
    return position > lo && position < hi;
#endif
}

RoR::SimVec3 CalcCollidedSide(const RoR::SimVec3& position,
    const RoR::SimVec3& lo, const RoR::SimVec3& hi)
{
    float min = position.x - lo.x;
    RoR::SimVec3 new_position(lo.x, position.y, position.z);

    float distance = position.y - lo.y;
    if (distance < min)
    {
        min = distance;
        new_position = RoR::SimVec3(position.x, lo.y, position.z);
    }

    distance = position.z - lo.z;
    if (distance < min)
    {
        min = distance;
        new_position = RoR::SimVec3(position.x, position.y, lo.z);
    }

    distance = hi.x - position.x;
    if (distance < min)
    {
        min = distance;
        new_position = RoR::SimVec3(hi.x, position.y, position.z);
    }

    distance = hi.y - position.y;
    if (distance < min)
    {
        min = distance;
        new_position = RoR::SimVec3(position.x, hi.y, position.z);
    }

    distance = hi.z - position.z;
    if (distance < min)
        new_position = RoR::SimVec3(position.x, position.y, hi.z);

    return new_position;
}

std::pair<bool, float> IntersectTriangle(const RoR::SimVec3& origin,
    const RoR::SimVec3& direction, const RoR::SimVec3& a,
    const RoR::SimVec3& b, const RoR::SimVec3& c)
{
    // Operation-for-operation transcription of OGRE 14.5.2
    // Math::intersects(ray, a, b, c) with both triangle sides enabled.
    const float epsilon = 1e-6f;
    const RoR::SimVec3 edge1 = b - a;
    const RoR::SimVec3 edge2 = c - a;
    const RoR::SimVec3 p = direction.crossProduct(edge2);
    const float determinant = edge1.dotProduct(p);

    if (determinant <= epsilon && determinant >= -epsilon)
        return std::make_pair(false, 0.0f);
    const float inverse_determinant = 1.0f / determinant;

    const RoR::SimVec3 t = origin - a;
    const float u = t.dotProduct(p) * inverse_determinant;
    if (u < 0.0f || u > 1.0f)
        return std::make_pair(false, 0.0f);

    const RoR::SimVec3 q = t.crossProduct(edge1);
    const float v = direction.dotProduct(q) * inverse_determinant;
    if (v < 0.0f || u + v > 1.0f)
        return std::make_pair(false, 0.0f);

    const float distance = edge2.dotProduct(q) * inverse_determinant;
    if (distance < 0.0f)
        return std::make_pair(false, 0.0f);

    return std::make_pair(true, distance);
}

std::pair<bool, float> IntersectBox(const RoR::SimVec3& origin,
    const RoR::SimVec3& direction, const RoR::SimVec3& minimum,
    const RoR::SimVec3& maximum)
{
    // Operation-for-operation transcription of OGRE 14.5.2
    // Math::intersects(ray, finite_axis_aligned_box).
    float lowest_distance = 0.0f;
    float distance;
    bool hit = false;
    RoR::SimVec3 hit_point;

    if (IsStrictlyWithin(origin, minimum, maximum))
        return std::make_pair(true, 0.0f);

    if (origin.x <= minimum.x && direction.x > 0.0f)
    {
        distance = (minimum.x - origin.x) / direction.x;
        hit_point = origin + direction * distance;
        if (hit_point.y >= minimum.y && hit_point.y <= maximum.y &&
            hit_point.z >= minimum.z && hit_point.z <= maximum.z &&
            (!hit || distance < lowest_distance))
        {
            hit = true;
            lowest_distance = distance;
        }
    }
    if (origin.x >= maximum.x && direction.x < 0.0f)
    {
        distance = (maximum.x - origin.x) / direction.x;
        hit_point = origin + direction * distance;
        if (hit_point.y >= minimum.y && hit_point.y <= maximum.y &&
            hit_point.z >= minimum.z && hit_point.z <= maximum.z &&
            (!hit || distance < lowest_distance))
        {
            hit = true;
            lowest_distance = distance;
        }
    }
    if (origin.y <= minimum.y && direction.y > 0.0f)
    {
        distance = (minimum.y - origin.y) / direction.y;
        hit_point = origin + direction * distance;
        if (hit_point.x >= minimum.x && hit_point.x <= maximum.x &&
            hit_point.z >= minimum.z && hit_point.z <= maximum.z &&
            (!hit || distance < lowest_distance))
        {
            hit = true;
            lowest_distance = distance;
        }
    }
    if (origin.y >= maximum.y && direction.y < 0.0f)
    {
        distance = (maximum.y - origin.y) / direction.y;
        hit_point = origin + direction * distance;
        if (hit_point.x >= minimum.x && hit_point.x <= maximum.x &&
            hit_point.z >= minimum.z && hit_point.z <= maximum.z &&
            (!hit || distance < lowest_distance))
        {
            hit = true;
            lowest_distance = distance;
        }
    }
    if (origin.z <= minimum.z && direction.z > 0.0f)
    {
        distance = (minimum.z - origin.z) / direction.z;
        hit_point = origin + direction * distance;
        if (hit_point.x >= minimum.x && hit_point.x <= maximum.x &&
            hit_point.y >= minimum.y && hit_point.y <= maximum.y &&
            (!hit || distance < lowest_distance))
        {
            hit = true;
            lowest_distance = distance;
        }
    }
    if (origin.z >= maximum.z && direction.z < 0.0f)
    {
        distance = (maximum.z - origin.z) / direction.z;
        hit_point = origin + direction * distance;
        if (hit_point.x >= minimum.x && hit_point.x <= maximum.x &&
            hit_point.y >= minimum.y && hit_point.y <= maximum.y &&
            (!hit || distance < lowest_distance))
        {
            hit = true;
            lowest_distance = distance;
        }
    }

    return std::make_pair(hit, lowest_distance);
}

} // namespace

RoR::CollisionWorldStorage::CollisionWorldStorage()
{
    for (int i = 0; i < HASH_POWER; ++i)
    {
        hashmask = hashmask << 1;
        hashmask++;
    }
    hashtable_height.fill(std::numeric_limits<float>::min());
}

unsigned int RoR::CollisionWorldStorage::hashfunc(unsigned int cell_id) const
{
    unsigned int hash = 0;
    for (int i = 0; i < 4; ++i)
    {
        hash ^= HASH_SBOX[reinterpret_cast<unsigned char*>(&cell_id)[i]];
        hash *= 3;
    }
    return hash & hashmask;
}

void RoR::CollisionWorldStorage::hash_add(int cell_x, int cell_z, int value, float height)
{
    const unsigned int cell_id = (cell_x << 16) + cell_z;
    const unsigned int pos = hashfunc(cell_id);
    hashtable[pos].emplace_back(cell_id, value);
    hashtable_height[pos] = std::max(hashtable_height[pos], height);
}

int RoR::CollisionWorldStorage::hash_find(int cell_x, int cell_z) const
{
    const unsigned int cell_id = (cell_x << 16) + cell_z;
    return static_cast<int>(hashfunc(cell_id));
}

int RoR::CollisionWorldStorage::addCollisionTri(SimVec3 p1, SimVec3 p2,
    SimVec3 p3, ground_model_t* ground_model)
{
    const int new_tri_index = static_cast<int>(m_collision_tris.size());
    collision_tri_t new_tri;
    new_tri.a = p1;
    new_tri.b = p2;
    new_tri.c = p3;
    new_tri.gm = ground_model;
    new_tri.enabled = true;

    collision_tri_transform_t new_transform;
    SimVec3 basis_x = p2 - p1;
    SimVec3 basis_y = p3 - p1;
    SimVec3 basis_z = basis_x.crossProduct(basis_y);
    basis_z.normalise();
    new_transform.reverse.SetColumn(0, basis_x);
    new_transform.reverse.SetColumn(1, basis_y);
    new_transform.reverse.SetColumn(2, basis_z);
    new_transform.forward = new_transform.reverse.Inverse();

    // SimAxisAlignedBox deliberately owns Vec3 rather than the application
    // SimVec3 alias. Copy components explicitly so this source stays free of
    // the renderer adapter header.
    new_tri.aab.merge(Vec3(p1.x, p1.y, p1.z));
    new_tri.aab.merge(Vec3(p2.x, p2.y, p2.z));
    new_tri.aab.merge(Vec3(p3.x, p3.y, p3.z));
    new_tri.aab.setMinimum(new_tri.aab.getMinimum() - Vec3(0.1f, 0.1f, 0.1f));
    new_tri.aab.setMaximum(new_tri.aab.getMaximum() + Vec3(0.1f, 0.1f, 0.1f));

    // Preserve the original vector makeCeil(0), makeFloor(MAXIMUM_CELL), and
    // float-to-int loop initialization order component by component.
    float cell_lo_x = new_tri.aab.getMinimum().x / static_cast<float>(CELL_SIZE);
    float cell_lo_z = new_tri.aab.getMinimum().z / static_cast<float>(CELL_SIZE);
    float cell_hi_x = new_tri.aab.getMaximum().x / static_cast<float>(CELL_SIZE);
    float cell_hi_z = new_tri.aab.getMaximum().z / static_cast<float>(CELL_SIZE);
    if (cell_lo_x < 0.0f) cell_lo_x = 0.0f;
    if (cell_lo_z < 0.0f) cell_lo_z = 0.0f;
    if (cell_hi_x < 0.0f) cell_hi_x = 0.0f;
    if (cell_hi_z < 0.0f) cell_hi_z = 0.0f;
    if (cell_lo_x > MAXIMUM_CELL) cell_lo_x = static_cast<float>(MAXIMUM_CELL);
    if (cell_lo_z > MAXIMUM_CELL) cell_lo_z = static_cast<float>(MAXIMUM_CELL);
    if (cell_hi_x > MAXIMUM_CELL) cell_hi_x = static_cast<float>(MAXIMUM_CELL);
    if (cell_hi_z > MAXIMUM_CELL) cell_hi_z = static_cast<float>(MAXIMUM_CELL);

    for (int cell_x = cell_lo_x; cell_x <= cell_hi_x; ++cell_x)
    {
        for (int cell_z = cell_lo_z; cell_z <= cell_hi_z; ++cell_z)
        {
            hash_add(cell_x, cell_z,
                new_tri_index + hash_coll_element_t::ELEMENT_TRI_BASE_INDEX,
                new_tri.aab.getMaximum().y);
        }
    }

    m_collision_aab.merge(new_tri.aab);
    m_collision_tri_transforms.push_back(new_transform);
    m_collision_tris.push_back(new_tri);
    assert(m_collision_tri_transforms.size() == m_collision_tris.size());
    return new_tri_index;
}

void RoR::CollisionWorldStorage::addCollisionMeshData(collision_mesh_t mesh,
    const SimVec3* vertices, size_t vertex_count, const unsigned* indices,
    size_t index_count, std::vector<int>* collision_triangles)
{
    const int collision_tri_start = static_cast<int>(m_collision_tris.size());
    for (int triangle = 0; triangle < static_cast<int>(index_count) / 3; ++triangle)
    {
        const int index = triangle * 3;
        const int triangle_id = addCollisionTri(vertices[indices[index]],
            vertices[indices[index + 1]], vertices[indices[index + 2]],
            mesh.ground_model);
        if (collision_triangles)
            collision_triangles->push_back(triangle_id);
    }

    mesh.num_verts = static_cast<int>(vertex_count);
    mesh.num_indices = static_cast<int>(index_count);
    mesh.collision_tri_start = collision_tri_start;
    mesh.collision_tri_count = static_cast<int>(m_collision_tris.size()) -
        collision_tri_start;
    m_collision_meshes.push_back(mesh);
}

void RoR::CollisionWorldStorage::registerCollisionMeshData(
    const collision_mesh_t& mesh)
{
    m_collision_meshes.push_back(mesh);
}

void RoR::CollisionWorldStorage::removeCollisionBox(int number)
{
    if (number > -1 && number < m_collision_boxes.size())
    {
        m_collision_boxes[number].enabled = false;
        if (m_collision_boxes[number].eventsourcenum >= 0 &&
            m_collision_boxes[number].eventsourcenum < free_eventsource)
        {
            eventsources[m_collision_boxes[number].eventsourcenum].es_enabled = false;
        }
        // Is it worth to update the hashmap? ~ ulteq 01/19
    }
}

void RoR::CollisionWorldStorage::removeCollisionTri(int number)
{
    if (number > -1 && number < m_collision_tris.size())
    {
        m_collision_tris[number].enabled = false;
        // Is it worth to update the hashmap? ~ ulteq 01/19
    }
}

RoR::ground_model_t* RoR::CollisionWorldStorage::getGroundModelByString(const std::string name)
{
    if (!ground_models.size() || ground_models.find(name) == ground_models.end())
        return nullptr;

    return &ground_models[name];
}

RoR::collision_box_t* RoR::CollisionWorldStorage::getBox(
    const std::string& inst, const std::string& box)
{
    for (int i = 0; i < free_eventsource; i++)
    {
        if (inst == eventsources[i].es_instance_name && box == eventsources[i].es_box_name)
        {
            return &m_collision_boxes[eventsources[i].es_cbox];
        }
    }
    return nullptr;
}

bool RoR::CollisionWorldStorage::isInside(SimVec3 pos, const std::string& inst,
    const std::string& box, float border)
{
    return isInside(pos, getBox(inst, box), border);
}

bool RoR::CollisionWorldStorage::isInside(SimVec3 pos, collision_box_t* cbox, float border)
{
    if (!cbox)
        return false;

    if (IsWithinBroadphase(pos, cbox->lo, cbox->hi, border))
    {
        if (cbox->refined || cbox->selfrotated)
        {
            // We may have a collision; change to the box's local frame.
            SimVec3 rpos = pos - cbox->center;
            if (cbox->refined)
            {
                rpos = RotateSimVector(cbox->unrot, rpos);
            }
            if (cbox->selfrotated)
            {
                rpos = rpos - cbox->selfcenter;
                rpos = RotateSimVector(cbox->selfunrot, rpos);
                rpos = rpos + cbox->selfcenter;
            }

            if (IsStrictlyWithin(rpos, cbox->relo, cbox->rehi))
            {
                return true;
            }
        }
        else
        {
            return true;
        }
    }
    return false;
}

bool RoR::CollisionWorldStorage::permitEvent(bool has_actor, ActorType actor_type,
    CollisionEventFilter filter) const
{
    switch (filter)
    {
    case EVENT_ALL:
        return true;
    case EVENT_AVATAR:
        return !has_actor;
    case EVENT_TRUCK:
    case EVENT_TRUCK_WHEELS: // The wheel-node check is performed separately.
        return has_actor && actor_type == TRUCK;
    case EVENT_AIRPLANE:
        return has_actor && actor_type == AIRPLANE;
    case EVENT_BOAT:
        return has_actor && actor_type == BOAT;
    default:
        return false;
    }
}

void RoR::CollisionWorldStorage::findPotentialEventBoxes(
    const SimAxisAlignedBox& actor_aabb, bool has_actor, ActorType actor_type,
    CollisionBoxPtrVec& out_boxes)
{
    // Find collision cells occupied by the actor (Y is up). The caller passes
    // the dedicated event-box bounds, not the broader collision bounds.
    const int cell_lo_x = (int)(actor_aabb.getMinimum().x / (float)CELL_SIZE);
    const int cell_lo_z = (int)(actor_aabb.getMinimum().z / (float)CELL_SIZE);
    const int cell_hi_x = (int)(actor_aabb.getMaximum().x / (float)CELL_SIZE);
    const int cell_hi_z = (int)(actor_aabb.getMaximum().z / (float)CELL_SIZE);

    for (int refx = cell_lo_x; refx <= cell_hi_x; refx++)
    {
        for (int refz = cell_lo_z; refz <= cell_hi_z; refz++)
        {
            const int hash = hash_find(refx, refz);
            const unsigned int cell_id = (refx << 16) + refz;

            for (size_t k = 0; k < hashtable[hash].size(); k++)
            {
                if (hashtable[hash][k].cell_id != cell_id)
                {
                    continue;
                }
                else if (hashtable[hash][k].IsCollisionBox())
                {
                    collision_box_t* cbox = &m_collision_boxes[hashtable[hash][k].element_index];

                    if (!cbox->enabled)
                        continue;

                    if (cbox->eventsourcenum != -1 &&
                        permitEvent(has_actor, actor_type, cbox->event_filter))
                    {
                        out_boxes.push_back(cbox);
                    }
                }
            }
        }
    }
}

bool RoR::CollisionWorldStorage::nodeCollisionBoxes(node_t* node, float dt,
    ground_model_t* default_ground_model, bool& force_camera,
    SimVec3& force_camera_position)
{
    const int refx = (int)(node->AbsPosition.x / CELL_SIZE);
    const int refz = (int)(node->AbsPosition.z / CELL_SIZE);
    const int hash = hash_find(refx, refz);
    const unsigned int cell_id = (refx << 16) + refz;

    if (node->AbsPosition.y > hashtable_height[hash])
        return false;

    return nodeCollisionBoxesInCell(node, dt, default_ground_model,
        force_camera, force_camera_position, hash, cell_id);
}

std::pair<bool, float> RoR::CollisionWorldStorage::intersectsTris(
    const SimVec3& origin, const SimVec3& direction)
{
    const int steps = (int)(direction.length() / (float)CELL_SIZE);
    int last_hash = -1;

    for (int i = 0; i <= steps; ++i)
    {
        const SimVec3 position = origin + direction * ((float)i / (float)steps);
        const int refx = (int)(position.x / (float)CELL_SIZE);
        const int refz = (int)(position.z / (float)CELL_SIZE);
        const int hash = hash_find(refx, refz);

        if (hash == last_hash)
            continue;
        last_hash = hash;

        for (size_t k = 0; k < hashtable[hash].size(); ++k)
        {
            if (!hashtable[hash][k].IsCollisionTri())
                continue;

            const int triangle_index = hashtable[hash][k].element_index -
                hash_coll_element_t::ELEMENT_TRI_BASE_INDEX;
            collision_tri_t* triangle = &m_collision_tris[triangle_index];
            if (!triangle->enabled)
                continue;

            const std::pair<bool, float> result = IntersectTriangle(origin,
                direction, triangle->a, triangle->b, triangle->c);
            if (result.first && result.second < 1.0f)
                return result;
        }
    }

    return std::make_pair(false, 0.0f);
}

std::pair<bool, float> RoR::CollisionWorldStorage::intersectsTerrain(
    const SimVec3& origin, const SimVec3& direction,
    TerrainHeightCallback callback, void* callback_context)
{
    const float ray_direction_length = direction.length();
    const float step_size = 0.1f;
    const SimVec3 normalized_direction = direction.normalisedCopy();

    for (float distance = 0.0f; distance <= ray_direction_length;
        distance += step_size)
    {
        const SimVec3 position = origin + normalized_direction * distance;
        const float terrain_height = callback(
            callback_context, position.x, position.z);
        if (terrain_height > position.y)
        {
            return std::make_pair(true,
                distance / ray_direction_length);
        }
    }

    return std::make_pair(false, 0.0f);
}

float RoR::CollisionWorldStorage::getSurfaceHeightBelow(float x, float z,
    float height, float terrain_height)
{
    float surface_height = terrain_height;
    const int refx = (int)(x / (float)CELL_SIZE);
    const int refz = (int)(z / (float)CELL_SIZE);
    const int hash = hash_find(refx, refz);
    const SimVec3 origin(x, hashtable_height[hash], z);
    const SimVec3 direction(0.0f, -1.0f, 0.0f);

    for (size_t k = 0; k < hashtable[hash].size(); ++k)
    {
        if (hashtable[hash][k].IsCollisionBox())
        {
            collision_box_t* box = &m_collision_boxes[hashtable[hash][k].element_index];
            if (!box->enabled || box->virt || surface_height >= box->hi.y)
                continue;
            if (x <= box->lo.x || z <= box->lo.z ||
                x >= box->hi.x || z >= box->hi.z)
            {
                continue;
            }

            SimVec3 position = origin - box->center;
            SimVec3 local_direction = direction;
            if (box->refined)
            {
                position = RotateSimVector(box->unrot, position);
                local_direction = RotateSimVector(box->unrot, local_direction);
            }
            if (box->selfrotated)
            {
                position = position - box->selfcenter;
                position = RotateSimVector(box->selfunrot, position);
                position = position + box->selfcenter;
                local_direction = RotateSimVector(box->selfunrot, local_direction);
            }

            const std::pair<bool, float> result = IntersectBox(position,
                local_direction, box->relo, box->rehi);
            if (!result.first)
                continue;

            SimVec3 hit = position + local_direction * result.second;
            if (box->selfrotated)
                hit = RotateSimVector(box->selfrot, hit);
            if (box->refined)
                hit = RotateSimVector(box->rot, hit);
            hit += box->center;
            if (hit.y < height)
                surface_height = std::max(surface_height, hit.y);
        }
        else
        {
            const int triangle_index = hashtable[hash][k].element_index -
                hash_coll_element_t::ELEMENT_TRI_BASE_INDEX;
            collision_tri_t* triangle = &m_collision_tris[triangle_index];
            if (!triangle->enabled)
                continue;

            const Vec3& minimum = triangle->aab.getMinimum();
            const Vec3& maximum = triangle->aab.getMaximum();
            if (surface_height >= maximum.y || x < minimum.x || z < minimum.z ||
                x > maximum.x || z > maximum.z)
            {
                continue;
            }

            const std::pair<bool, float> result = IntersectTriangle(origin,
                direction, triangle->a, triangle->b, triangle->c);
            if (result.first && origin.y - result.second < height)
                surface_height = std::max(surface_height, origin.y - result.second);
        }
    }

    return surface_height;
}

bool RoR::CollisionWorldStorage::collisionCorrect(SimVec3* position,
    bool invoke_script_callbacks, CollisionBoxCallback callback,
    void* callback_context, bool& force_camera,
    SimVec3& force_camera_position)
{
    const int refx = (int)(position->x / CELL_SIZE);
    const int refz = (int)(position->z / CELL_SIZE);
    const int hash = hash_find(refx, refz);

    if (position->y > hashtable_height[hash])
        return false;

    collision_tri_t* nearest_triangle = nullptr;
    collision_tri_transform_t* nearest_transform = nullptr;
    float nearest_distance = 100.0f;
    SimVec3 nearest_point;
    bool contacted = false;
    bool script_callback_invoked = false;

    for (size_t k = 0; k < hashtable[hash].size(); ++k)
    {
        if (hashtable[hash][k].IsCollisionBox())
        {
            collision_box_t* box = &m_collision_boxes[hashtable[hash][k].element_index];
            if (!box->enabled || !IsStrictlyWithin(*position, box->lo, box->hi))
                continue;

            SimVec3 local_position = *position;
            bool inside = true;
            if (box->refined || box->selfrotated)
            {
                local_position = local_position - box->center;
                if (box->refined)
                    local_position = RotateSimVector(box->unrot, local_position);
                if (box->selfrotated)
                {
                    local_position = local_position - box->selfcenter;
                    local_position = RotateSimVector(box->selfunrot, local_position);
                    local_position = local_position + box->selfcenter;
                }
                inside = IsStrictlyWithin(local_position, box->relo, box->rehi);
            }

            if (!inside)
                continue;

            if (box->eventsourcenum != -1 &&
                permitEvent(false, NOT_DRIVEABLE, box->event_filter) &&
                invoke_script_callbacks)
            {
                if (callback != nullptr)
                    callback(callback_context, box);
                script_callback_invoked = true;
            }
            if (box->camforced && !force_camera)
            {
                force_camera = true;
                force_camera_position = box->campos;
            }
            if (box->virt)
                continue;

            contacted = true;
            if (box->refined || box->selfrotated)
            {
                local_position = CalcCollidedSide(local_position, box->relo, box->rehi);
                if (box->selfrotated)
                {
                    local_position = local_position - box->selfcenter;
                    local_position = RotateSimVector(box->selfrot, local_position);
                    local_position = local_position + box->selfcenter;
                }
                if (box->refined)
                    local_position = RotateSimVector(box->rot, local_position);
                *position = local_position + box->center;
            }
            else
            {
                *position = CalcCollidedSide(*position, box->lo, box->hi);
            }
        }
        else
        {
            const int triangle_index = hashtable[hash][k].element_index -
                hash_coll_element_t::ELEMENT_TRI_BASE_INDEX;
            collision_tri_t* triangle = &m_collision_tris[triangle_index];
            if (!triangle->enabled)
                continue;

            const Vec3& lo = triangle->aab.getMinimum();
            const Vec3& hi = triangle->aab.getMaximum();
            if (position->x < lo.x || position->y < lo.y || position->z < lo.z ||
                position->x > hi.x || position->y > hi.y || position->z > hi.z)
            {
                continue;
            }

            collision_tri_transform_t* transform = &m_collision_tri_transforms[triangle_index];
            const SimVec3 point = transform->forward * (*position - triangle->a);
            if (point.x >= 0.0f && point.y >= 0.0f &&
                (point.x + point.y) <= 1.0f && point.z < 0.0f && point.z > -0.1f &&
                -point.z < nearest_distance)
            {
                nearest_triangle = triangle;
                nearest_transform = transform;
                nearest_distance = -point.z;
                nearest_point = point;
            }
        }
    }

    if (invoke_script_callbacks && !script_callback_invoked)
        clearEventCache();

    if (nearest_triangle != nullptr)
    {
        contacted = true;
        nearest_point.z = 0.0f;
        *position = (nearest_transform->reverse * nearest_point) + nearest_triangle->a;
    }
    return contacted;
}

bool RoR::CollisionWorldStorage::nodeCollisionTriangles(node_t* node, float dt)
{
    const int refx = (int)(node->AbsPosition.x / CELL_SIZE);
    const int refz = (int)(node->AbsPosition.z / CELL_SIZE);
    const int hash = hash_find(refx, refz);
    const unsigned int cell_id = (refx << 16) + refz;

    if (node->AbsPosition.y > hashtable_height[hash])
        return false;

    return nodeCollisionTrianglesInCell(node, dt, hash, cell_id);
}

bool RoR::CollisionWorldStorage::nodeCollision(node_t* node, float dt,
    ground_model_t* default_ground_model, bool& force_camera,
    SimVec3& force_camera_position)
{
    const int refx = (int)(node->AbsPosition.x / CELL_SIZE);
    const int refz = (int)(node->AbsPosition.z / CELL_SIZE);
    const int hash = hash_find(refx, refz);
    const unsigned int cell_id = (refx << 16) + refz;

    if (node->AbsPosition.y > hashtable_height[hash])
        return false;

    const bool box_contact = nodeCollisionBoxesInCell(node, dt,
        default_ground_model, force_camera, force_camera_position, hash, cell_id);
    const bool triangle_contact = nodeCollisionTrianglesInCell(node, dt, hash, cell_id);
    return box_contact || triangle_contact;
}

bool RoR::CollisionWorldStorage::nodeCollisionBoxesInCell(node_t* node, float dt,
    ground_model_t* default_ground_model, bool& force_camera,
    SimVec3& force_camera_position, int hash, unsigned int cell_id)
{
    bool contacted = false;

    for (size_t k = 0; k < hashtable[hash].size(); k++)
    {
        if (hashtable[hash][k].cell_id != cell_id ||
            !hashtable[hash][k].IsCollisionBox())
        {
            continue;
        }

        collision_box_t* cbox = &m_collision_boxes[hashtable[hash][k].element_index];
        if (!cbox->enabled || !IsStrictlyWithin(node->AbsPosition, cbox->lo, cbox->hi))
            continue;

        SimVec3 position = node->AbsPosition;
        const SimVec3* collision_lo = &cbox->lo;
        const SimVec3* collision_hi = &cbox->hi;
        if (cbox->refined || cbox->selfrotated)
        {
            position = position - cbox->center;
            if (cbox->refined)
            {
                position = RotateSimVector(cbox->unrot, position);
            }
            if (cbox->selfrotated)
            {
                position = position - cbox->selfcenter;
                position = RotateSimVector(cbox->selfunrot, position);
                position = position + cbox->selfcenter;
            }
            if (!IsStrictlyWithin(position, cbox->relo, cbox->rehi))
                continue;

            collision_lo = &cbox->relo;
            collision_hi = &cbox->rehi;
        }

        if (cbox->camforced && !force_camera)
        {
            force_camera = true;
            force_camera_position = cbox->campos;
        }
        if (cbox->virt)
            continue;

        contacted = true;
        float t = collision_hi->z - position.z;
        float min = position.z - collision_lo->z;
        SimVec3 normal = SimVec3(0.0f, 0.0f, -1.0f);
        if (t < min) { min = t; normal = SimVec3(0.0f, 0.0f, 1.0f); } // north
        t = position.x - collision_lo->x;
        if (t < min) { min = t; normal = SimVec3(-1.0f, 0.0f, 0.0f); } // west
        t = collision_hi->x - position.x;
        if (t < min) { min = t; normal = SimVec3(1.0f, 0.0f, 0.0f); } // east
        t = position.y - collision_lo->y;
        if (t < min) { min = t; normal = SimVec3(0.0f, -1.0f, 0.0f); } // down
        t = collision_hi->y - position.y;
        if (t < min) { min = t; normal = SimVec3(0.0f, 1.0f, 0.0f); } // up

        if (cbox->selfrotated)
            normal = RotateSimVector(cbox->selfrot, normal);
        if (cbox->refined)
            normal = RotateSimVector(cbox->rot, normal);

        node->Forces += primitiveCollision(
            node, node->Velocity, node->mass, normal, dt, default_ground_model);
        node->nd_last_collision_gm = default_ground_model;
    }

    return contacted;
}

bool RoR::CollisionWorldStorage::nodeCollisionTrianglesInCell(
    node_t* node, float dt, int hash, unsigned int cell_id)
{
    collision_tri_t* nearest_triangle = nullptr;
    collision_tri_transform_t* nearest_transform = nullptr;
    float nearest_distance = 100.0f;

    for (size_t k = 0; k < hashtable[hash].size(); ++k)
    {
        if (hashtable[hash][k].cell_id != cell_id ||
            !hashtable[hash][k].IsCollisionTri())
        {
            continue;
        }

        const int triangle_index = hashtable[hash][k].element_index -
            hash_coll_element_t::ELEMENT_TRI_BASE_INDEX;
        collision_tri_t* triangle = &m_collision_tris[triangle_index];
        if (!triangle->enabled)
            continue;
        if (node->AbsPosition.y > triangle->aab.getMaximum().y ||
            node->AbsPosition.y < triangle->aab.getMinimum().y ||
            node->AbsPosition.x > triangle->aab.getMaximum().x ||
            node->AbsPosition.x < triangle->aab.getMinimum().x ||
            node->AbsPosition.z > triangle->aab.getMaximum().z ||
            node->AbsPosition.z < triangle->aab.getMinimum().z)
        {
            continue;
        }

        collision_tri_transform_t* transform = &m_collision_tri_transforms[triangle_index];
        const SimVec3 point = transform->forward * (node->AbsPosition - triangle->a);
        if (point.x >= 0.0f && point.y >= 0.0f &&
            (point.x + point.y) <= 1.0f && point.z < 0.0f && point.z > -0.1f &&
            -point.z < nearest_distance)
        {
            nearest_triangle = triangle;
            nearest_transform = transform;
            nearest_distance = -point.z;
        }
    }

    if (nearest_triangle == nullptr)
        return false;

    const SimVec3 normal = nearest_transform->reverse * SimVec3(0.0f, 0.0f, 1.0f);
    node->Forces += primitiveCollision(node, node->Velocity, node->mass,
        normal, dt, nearest_triangle->gm);
    node->nd_last_collision_gm = nearest_triangle->gm;
    return true;
}
