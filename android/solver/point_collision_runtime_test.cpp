// Trussline standalone solver - production point-collision runtime gate.
//
// Exercises the real PointColDetector and DynamicCollisions implementations
// over real Actor instances. No detector, kd-tree, triangle, or force-response
// algorithm is duplicated here.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#define TL_SOLVER_STANDALONE 1
#include "harness_actor_factory.h"
#include "harness_collision_world.h"

#include "Actor.h"
#include "ActorManager.h"
#include "DynamicCollisions.h"
#include "PointColDetector.h"
#include "SimConstants.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace
{

tl_node_desc MakeNode(float x, float y, float z)
{
    tl_node_desc node = {};
    node.position.x = x;
    node.position.y = y;
    node.position.z = z;
    node.mass = 10.f;
    return node;
}

tlscene::Scene MakeTriangleScene(float origin_x, bool include_hit_node)
{
    tlscene::Scene scene;
    scene.physics_dt = TL_PHYSICS_DT;
    scene.origin.x = origin_x;

    // Resolve* passes these to Triangle as (na, nb, no). This winding makes
    // the production normal point upward: (na-no) cross (nb-no) == +Y.
    scene.nodes.push_back(MakeNode(0.f, 0.f, 0.f));
    scene.nodes.push_back(MakeNode(0.f, 0.f, 1.f));
    scene.nodes.push_back(MakeNode(1.f, 0.f, 0.f));
    if (include_hit_node)
        scene.nodes.push_back(MakeNode(0.25f, 0.04f, 0.25f));
    return scene;
}

tlscene::Scene MakePointScene(float x, float y, float z)
{
    tlscene::Scene scene;
    scene.physics_dt = TL_PHYSICS_DT;
    scene.nodes.push_back(MakeNode(x, y, z));
    return scene;
}

void InstallCollisionTriangle(RoR::Actor* actor)
{
    actor->ar_num_cabs = 1;
    actor->ar_cabs[0] = 0; // no
    actor->ar_cabs[1] = 1; // na
    actor->ar_cabs[2] = 2; // nb
    actor->ar_num_collcabs = 1;
    actor->ar_collcabs[0] = 0;
    actor->ar_collision_range = 0.1f;
}

bool NearlyEqual(float left, float right, float tolerance = 0.01f)
{
    return std::fabs(left - right) <= tolerance;
}

float SumForceY(const RoR::Actor* actor)
{
    float result = 0.f;
    for (int i = 0; i < actor->ar_num_nodes; ++i)
        result += actor->ar_nodes[i].Forces.y;
    return result;
}

void SetPointPosition(RoR::Actor* actor, float x, float y, float z)
{
    actor->ar_nodes[0].AbsPosition = RoR::SimVec3(x, y, z);
    actor->ar_nodes[0].RelPosition = actor->ar_nodes[0].AbsPosition - actor->ar_origin;
    actor->UpdateBoundingBoxes();
}

} // namespace

int main()
{
    RoR::ActorManager manager;
    std::string error;

    RoR::Actor* surface = harness::BuildActor(
        MakeTriangleScene(0.f, false), error, &manager, 51, 0);
    RoR::Actor* point = harness::BuildActor(
        MakePointScene(0.25f, 0.04f, 0.25f), error, &manager, 52, 1);
    RoR::Actor* self = harness::BuildActor(
        MakeTriangleScene(10.f, true), error, &manager, 53, 2);
    if (surface == nullptr || point == nullptr || self == nullptr)
    {
        std::fprintf(stderr, "point-collision actor build failed: %s\n", error.c_str());
        return 2;
    }

    // Actor destruction is application-owned. Match the other production
    // harnesses by retaining one reference beyond ActorManager's vector.
    surface->AddRef();
    point->AddRef();
    self->AddRef();
    manager.GetActors().push_back(RoR::ActorPtr(surface));
    manager.GetActors().push_back(RoR::ActorPtr(point));
    manager.GetActors().push_back(RoR::ActorPtr(self));

    InstallCollisionTriangle(surface);
    InstallCollisionTriangle(self);
    surface->ar_update_physics = true;
    point->ar_update_physics = true;
    self->ar_update_physics = true;

    point->ar_nodes[0].nd_contactable = true;
    point->ar_num_contactable_nodes = 1;
    self->ar_nodes[3].nd_contacter = true;
    self->ar_num_contacters = 1;

    surface->UpdateBoundingBoxes();
    point->UpdateBoundingBoxes();
    self->UpdateBoundingBoxes();

    RoR::PointColDetector inter(manager.GetActorById(51));
    inter.UpdateInterPoint(manager);
    inter.query(RoR::Vec3(0.f, 0.f, 0.f), RoR::Vec3(0.f, 0.f, 1.f),
                RoR::Vec3(1.f, 0.f, 0.f), surface->ar_collision_range);
    if (!surface->ar_collision_relevant || inter.hit_list.size() != 1 ||
        inter.hit_pointid_list[inter.hit_list[0]].actorid != 52 ||
        inter.hit_pointid_list[inter.hit_list[0]].nodenum != 0)
    {
        std::fprintf(stderr, "initial inter-point kd query mismatch\n");
        return 3;
    }

    // Exercise collision-partner removal and re-entry without querying the
    // intentionally empty kd tree (the manager has the same relevance guard).
    SetPointPosition(point, 5.f, 0.04f, 0.25f);
    inter.UpdateInterPoint(manager);
    if (surface->ar_collision_relevant)
    {
        std::fprintf(stderr, "inter-point broadphase exit mismatch\n");
        return 4;
    }

    SetPointPosition(point, 0.40f, 0.04f, 0.25f);
    inter.UpdateInterPoint(manager);
    inter.query(RoR::Vec3(0.39f, 0.03f, 0.24f), RoR::Vec3(0.41f, 0.03f, 0.24f),
                RoR::Vec3(0.40f, 0.05f, 0.26f), 0.f);
    if (!surface->ar_collision_relevant || inter.hit_list.size() != 1)
    {
        std::fprintf(stderr, "inter-point broadphase re-entry mismatch\n");
        return 5;
    }

    // Same partner and point count: this takes the cached-position refresh
    // path rather than rebuilding the detector's reference arrays.
    SetPointPosition(point, 0.30f, 0.04f, 0.25f);
    inter.UpdateInterPoint(manager);
    inter.query(RoR::Vec3(0.29f, 0.03f, 0.24f), RoR::Vec3(0.31f, 0.03f, 0.24f),
                RoR::Vec3(0.30f, 0.05f, 0.26f), 0.f);
    if (inter.hit_list.size() != 1)
    {
        std::fprintf(stderr, "inter-point cached-position refresh mismatch\n");
        return 6;
    }

    SetPointPosition(point, 0.25f, 0.04f, 0.25f);
    inter.UpdateInterPoint(manager);
    point->ar_nodes[0].Forces = RoR::SimVec3(0.f, -100.f, 0.f);
    point->ar_nodes[0].Velocity = RoR::SimVec3(0.f, -1.f, 0.f);
    const float inter_force_before = SumForceY(surface) + SumForceY(point);
    RoR::ResolveInterActorCollisions(manager, PHYSICS_DT, inter,
        surface->ar_num_collcabs, surface->ar_collcabs, surface->ar_cabs,
        surface->ar_inter_collcabrate, surface->ar_nodes,
        surface->ar_collision_range, *RoR::GetHarnessCollisionGroundModel());
    const float inter_force_after = SumForceY(surface) + SumForceY(point);
    if (!point->ar_nodes[0].nd_has_mesh_contact ||
        point->ar_nodes[0].nd_last_collision_gm != RoR::GetHarnessCollisionGroundModel() ||
        !surface->ar_nodes[0].nd_has_mesh_contact ||
        !surface->ar_nodes[1].nd_has_mesh_contact ||
        !surface->ar_nodes[2].nd_has_mesh_contact ||
        point->ar_nodes[0].Forces.y <= -100.f ||
        !NearlyEqual(inter_force_before, inter_force_after))
    {
        std::fprintf(stderr,
            "inter-actor response mismatch: before=%g after=%g hit_force=%g contact=%d\n",
            inter_force_before, inter_force_after, point->ar_nodes[0].Forces.y,
            point->ar_nodes[0].nd_has_mesh_contact ? 1 : 0);
        return 7;
    }

    RoR::PointColDetector intra(manager.GetActorById(53));
    intra.UpdateIntraPoint(manager);
    intra.query(RoR::Vec3(10.f, 0.f, 0.f), RoR::Vec3(10.f, 0.f, 1.f),
                RoR::Vec3(11.f, 0.f, 0.f), self->ar_collision_range);
    if (intra.hit_list.size() != 1 ||
        intra.hit_pointid_list[intra.hit_list[0]].actorid != 53 ||
        intra.hit_pointid_list[intra.hit_list[0]].nodenum != 3)
    {
        std::fprintf(stderr, "intra-point kd query mismatch\n");
        return 8;
    }

    self->ar_nodes[3].Forces = RoR::SimVec3(0.f, -100.f, 0.f);
    self->ar_nodes[3].Velocity = RoR::SimVec3(0.f, -1.f, 0.f);
    const float intra_force_before = SumForceY(self);
    RoR::ResolveIntraActorCollisions(PHYSICS_DT, intra,
        self->ar_num_collcabs, self->ar_collcabs, self->ar_cabs,
        self->ar_intra_collcabrate, self->ar_nodes,
        self->ar_collision_range, *RoR::GetHarnessCollisionGroundModel());
    const float intra_force_after = SumForceY(self);
    if (self->ar_intra_collcabrate[0].rate != -20000 ||
        self->ar_nodes[3].Forces.y <= -100.f ||
        !NearlyEqual(intra_force_before, intra_force_after))
    {
        std::fprintf(stderr,
            "intra-actor response mismatch: before=%g after=%g hit_force=%g rate=%d\n",
            intra_force_before, intra_force_after, self->ar_nodes[3].Forces.y,
            self->ar_intra_collcabrate[0].rate);
        return 9;
    }

    std::printf(
        "production point collision test: PASS (actors=3 broadphase_transitions=2 "
        "refreshes=1 inter_hits=1 intra_hits=1 inter_contacts=1 intra_contacts=1)\n");
    return 0;
}
