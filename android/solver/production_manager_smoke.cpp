// Standalone runtime gate for the production ActorManager core.
//
// This deliberately uses ActorManager::UpdatePhysicsSimulation rather than
// mirroring its call order in a harness driver. It therefore force-links the
// ActorManager.cpp object from the standalone archive and executes its actor
// lookup, task fan-out, fixed-step loop, free-force pass, and post-step state.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#define TL_SOLVER_STANDALONE 1
#include "harness_actor_factory.h"
#include "harness_collision_world.h"

#include "Actor.h"
#include "ActorManager.h"
#include "CollisionWorldStorage.h"
#include "SimConstants.h"

#include <cstdio>
#include <memory>
#include <new>
#include <string>

namespace RoR
{
struct HarnessActorManagerAccess
{
    static void SetPhysicsSteps(ActorManager& manager, int steps)
    {
        manager.m_physics_steps = steps;
    }

    static void LaunchPhysicsSimulationTask(ActorManager& manager)
    {
        manager.LaunchPhysicsSimulationTask();
    }

    static void SeedCleanupState(ActorManager& manager)
    {
        manager.m_total_sim_time = 3.0f;
        manager.m_last_simulation_speed = 0.75f;
        manager.m_simulation_paused = true;
        manager.m_simulation_speed = 0.25f;
    }

    static bool CleanupStateWasReset(const ActorManager& manager)
    {
        return manager.m_total_sim_time == 0.0f &&
            manager.m_last_simulation_speed == 0.1f &&
            !manager.m_simulation_paused &&
            manager.m_simulation_speed == 1.0f;
    }
};
} // namespace RoR

namespace
{

class HarnessCollisionWorld : public RoR::CollisionWorldStorage
{
public:
    void InstallWorldObjects()
    {
        RoR::collision_box_t box = {};
        box.enabled = true;
        box.virt = true;
        box.eventsourcenum = 0;
        box.event_filter = RoR::EVENT_ALL;
        box.lo = RoR::SimVec3(-2.0f, 1.0f, -2.0f);
        box.hi = RoR::SimVec3(2.0f, 4.0f, 2.0f);
        box.relo = box.lo;
        box.rehi = box.hi;
        m_collision_boxes.push_back(box);

        eventsources[0].es_instance_name = "manager-world";
        eventsources[0].es_box_name = "first-actor-event";
        eventsources[0].es_script_handler = -1;
        eventsources[0].es_cbox = 0;
        eventsources[0].es_enabled = true;
        free_eventsource = 1;

        // The first actor's padded event AABB truncates to cell (0,0). The
        // second actor is at x=20 and therefore cannot see this entry.
        hash_add(0, 0, 0, box.hi.y);

        RoR::collision_box_t physical_box = {};
        physical_box.enabled = true;
        physical_box.virt = false;
        physical_box.eventsourcenum = -1;
        physical_box.lo = RoR::SimVec3(19.0f, 2.5f, -1.0f);
        physical_box.hi = RoR::SimVec3(21.0f, 3.1f, 1.0f);
        physical_box.relo = physical_box.lo;
        physical_box.rehi = physical_box.hi;
        m_collision_boxes.push_back(physical_box);
        hash_add(10, 0, 1, physical_box.hi.y);

        // Upward-wound triangle with the first actor's moving node 5 cm inside
        // its legacy 10 cm collision volume. The fixed node is below the AABB.
        RoR::collision_tri_t triangle;
        triangle.a = RoR::SimVec3(-2.0f, 3.05f, -2.0f);
        triangle.b = RoR::SimVec3(-2.0f, 3.05f, 3.0f);
        triangle.c = RoR::SimVec3(3.0f, 3.05f, -2.0f);
        triangle.aab = RoR::SimAxisAlignedBox(
            RoR::Vec3(-2.1f, 2.95f, -2.1f), RoR::Vec3(3.1f, 3.15f, 3.1f));
        triangle.gm = RoR::GetHarnessCollisionGroundModel();
        triangle.enabled = true;
        m_collision_tris.push_back(triangle);

        RoR::collision_tri_transform_t transform;
        RoR::SimVec3 axis_x = triangle.b - triangle.a;
        RoR::SimVec3 axis_y = triangle.c - triangle.a;
        RoR::SimVec3 axis_z = axis_x.crossProduct(axis_y);
        axis_z.normalise();
        transform.reverse.SetColumn(0, axis_x);
        transform.reverse.SetColumn(1, axis_y);
        transform.reverse.SetColumn(2, axis_z);
        transform.forward = transform.reverse.Inverse();
        m_collision_tri_transforms.push_back(transform);
        hash_add(0, 0, hash_coll_element_t::ELEMENT_TRI_BASE_INDEX, 3.15f);
    }
};

tl_node_desc MakeNode(float x, float y, float z, uint32_t flags)
{
    tl_node_desc node = {};
    node.position.x = x;
    node.position.y = y;
    node.position.z = z;
    node.mass = 10.f;
    node.flags = flags;
    return node;
}

tlscene::Scene MakeScene(float origin_x)
{
    tlscene::Scene scene;
    scene.physics_dt = TL_PHYSICS_DT;
    scene.origin.x = origin_x;
    scene.nodes.push_back(MakeNode(0.f, 2.f, 0.f, TL_NODE_IMMOVABLE));
    scene.nodes.push_back(MakeNode(0.f, 3.f, 0.f, 0));

    tl_beam_desc beam = {};
    beam.node_a = 0;
    beam.node_b = 1;
    beam.spring = 1000.f;
    beam.damping = 10.f;
    beam.length = 1.f;
    beam.shortbound = 1.f;
    beam.longbound = 1.f;
    beam.maxposstress = 1000000.f;
    beam.maxnegstress = -1000000.f;
    beam.minmaxposnegstress = 1000000.f;
    beam.strength = 1000000.f;
    scene.beams.push_back(beam);
    return scene;
}

} // namespace

int main()
{
    RoR::ActorManager manager;
    std::string error;
    RoR::Actor* first = harness::BuildActor(MakeScene(0.f), error, &manager, 41, 0);
    if (first == nullptr)
    {
        std::fprintf(stderr, "first manager actor build failed: %s\n", error.c_str());
        return 2;
    }
    RoR::Actor* second = harness::BuildActor(MakeScene(20.f), error, &manager, 42, 1);
    if (second == nullptr)
    {
        std::fprintf(stderr, "second manager actor build failed: %s\n", error.c_str());
        return 2;
    }
    RoR::Actor* third = harness::BuildActor(MakeScene(40.f), error, &manager, 43, 2);
    if (third == nullptr)
    {
        std::fprintf(stderr, "third manager actor build failed: %s\n", error.c_str());
        return 2;
    }

    manager.GetActors().push_back(RoR::ActorPtr(first));
    manager.GetActors().push_back(RoR::ActorPtr(second));
    manager.GetActors().push_back(RoR::ActorPtr(third));

    if (manager.GetActorById(41).GetRef() != first ||
        manager.GetActorById(42).GetRef() != second ||
        manager.GetActorById(43).GetRef() != third ||
        manager.GetActorById(999) != nullptr)
    {
        std::fprintf(stderr, "production ActorManager lookup mismatch\n");
        return 3;
    }

    const std::pair<RoR::ActorPtr, float> nearest =
        manager.GetNearestActor(RoR::SimVec3(19.f, 2.f, 0.f));
    if (nearest.first.GetRef() != second || nearest.second < 0.9f || nearest.second > 1.1f)
    {
        std::fprintf(stderr, "production ActorManager nearest-actor mismatch: distance=%g\n",
                     nearest.second);
        return 4;
    }

    const float before_first = first->ar_nodes[1].AbsPosition.y;
    const float before_second = second->ar_nodes[1].AbsPosition.y;
    const float before_third = third->ar_nodes[1].AbsPosition.y;
    std::unique_ptr<HarnessCollisionWorld> collision_world(
        new (std::nothrow) HarnessCollisionWorld());
    if (!collision_world)
    {
        std::fprintf(stderr, "collision world allocation failed\n");
        return 5;
    }
    collision_world->InstallWorldObjects();
    RoR::InstallHarnessCollisionWorld(collision_world.get());
    RoR::ResetHarnessEventCounters();

    RoR::HarnessActorManagerAccess::SetPhysicsSteps(manager, 4);
    RoR::HarnessActorManagerAccess::LaunchPhysicsSimulationTask(manager);
    manager.SyncWithSimThread();

    if (!first->ar_update_physics || !second->ar_update_physics ||
        !third->ar_update_physics ||
        first->ar_nodes[1].AbsPosition.y > before_first ||
        second->ar_nodes[1].AbsPosition.y > before_second ||
        third->ar_nodes[1].AbsPosition.y >= before_third ||
        third->getVelocity().squaredLength() == 0.f)
    {
        std::fprintf(stderr,
            "production ActorManager fixed-step mismatch: first=%g->%g second=%g->%g third=%g->%g\n",
            before_first, first->ar_nodes[1].AbsPosition.y,
            before_second, second->ar_nodes[1].AbsPosition.y,
            before_third, third->ar_nodes[1].AbsPosition.y);
        return 5;
    }

    if (RoR::GetHarnessQueuedScriptCallbackCount() != 1 ||
        RoR::GetHarnessEventEnterCount() != 1 ||
        RoR::GetHarnessEventExitCount() != 0 ||
        RoR::GetHarnessNodeBoxContactCount() != 4 ||
        RoR::GetHarnessNodeTriangleContactCount() != 4)
    {
        std::fprintf(stderr,
            "production collision-world mismatch: callbacks=%d enter=%d exit=%d box_contacts=%d triangle_contacts=%d\n",
            RoR::GetHarnessQueuedScriptCallbackCount(),
            RoR::GetHarnessEventEnterCount(), RoR::GetHarnessEventExitCount(),
            RoR::GetHarnessNodeBoxContactCount(),
            RoR::GetHarnessNodeTriangleContactCount());
        return 6;
    }

    RoR::InstallHarnessCollisionWorld(nullptr);

    const float first_delta = first->ar_nodes[1].AbsPosition.y - before_first;
    const float second_delta = second->ar_nodes[1].AbsPosition.y - before_second;
    const float third_delta = third->ar_nodes[1].AbsPosition.y - before_third;

    // Hold the same sort of intrusive owner a script may retain while the
    // manager disposes and removes an Actor. References from FreeForces must
    // be pruned before the Actor leaves the manager vector.
    RoR::ActorPtr disposed_second(second);
    RoR::FreeForce remove_with_second;
    remove_with_second.ffc_base_actor = disposed_second;
    remove_with_second.ffc_target_actor = RoR::ActorPtr(first);
    manager.GetFreeForces().push_back(remove_with_second);

    RoR::FreeForce keep_until_cleanup;
    keep_until_cleanup.ffc_base_actor = RoR::ActorPtr(first);
    keep_until_cleanup.ffc_target_actor = RoR::ActorPtr(third);
    manager.GetFreeForces().push_back(keep_until_cleanup);

    manager.DeleteActorInternal(disposed_second);
    if (disposed_second->ar_state != RoR::ActorState::DISPOSED ||
        manager.GetActors().size() != 2 ||
        manager.GetActors()[0].GetRef() != first ||
        manager.GetActors()[1].GetRef() != third ||
        first->ar_vector_index != 0 || third->ar_vector_index != 1 ||
        manager.GetFreeForces().size() != 1)
    {
        std::fprintf(stderr, "production ActorManager deletion mismatch\n");
        return 7;
    }

    // A repeated request for a disposed Actor is intentionally a no-op.
    manager.DeleteActorInternal(disposed_second);
    if (manager.GetActors().size() != 2 || manager.GetFreeForces().size() != 1)
    {
        std::fprintf(stderr, "production ActorManager repeated deletion mismatch\n");
        return 8;
    }

    RoR::HarnessActorManagerAccess::SeedCleanupState(manager);
    manager.CleanUpSimulation();
    if (!manager.GetActors().empty() || !manager.GetFreeForces().empty() ||
        !RoR::HarnessActorManagerAccess::CleanupStateWasReset(manager))
    {
        std::fprintf(stderr, "production ActorManager cleanup mismatch\n");
        return 9;
    }

    std::printf(
        "production ActorManager smoke: PASS (actors=3 steps=4 event_enters=1 callbacks=1 box_contacts=4 triangle_contacts=4 dy=%g/%g/%g)\n",
        first_delta, second_delta, third_delta);
    return 0;
}
