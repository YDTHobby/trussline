// Harness-side implementations of the application-adapter contract that the
// PRODUCTION force loop (ActorForcesEuler.cpp) links against, plus loud abort
// stubs for symbols whose real definitions are still application-side.
//
// Three categories, kept deliberately distinct:
//
//  1. ADAPTER CONTRACT - the ActorAmbient/ActorNotify functions. These are the
//     seam the whole extraction was built around; the harness provides flat
//     world semantics matching the transcribed kernel's defaults. PLACEHOLDER
//     SEMANTICS until the run phase defines the real flat-ground contract.
//
//  2. OUT-OF-LINE STRUCTURE MEMBERS - tiny ctors/dtors that live in SimData.cpp
//     application-side purely for include-hygiene reasons.
//
//  3. ABORT STUBS - application-leaf Actor/subsystem methods that are
//     null-guarded for ground vehicles (no bundled vehicle has
//     animators, airbrakes, buoycabs, wings, screwprops, or a replay buffer in
//     the harness). Reaching one is a bug, so they abort loudly rather than
//     silently doing nothing.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#define TL_SOLVER_STANDALONE 1
#include "Actor.h"
#include "ActorAmbient.h"
#include "ActorNotify.h"
#include "ActorManager.h"
#include "CollisionWorldStorage.h"
#include "AirBrake.h"
#include "Airfoil.h"
#include "Buoyance.h"
#include "DynamicCollisions.h" // primitiveCollision(): the real extracted TU (V-71)
#include "Engine.h"
#include "FlexAirfoil.h"
#include "Replay.h"
#include "ScrewProp.h"
#include "TyrePressure.h"
#include "Wavefield.h"
#include "harness_collision_world.h"

#include <cstdio>
#include <cstdlib>

namespace RoR {

// The harness is single-threaded; satisfy the intrusive base's assertion hook.
bool RefCountingObjectIsMainThread() { return true; }

// --- 1. Adapter contract (flat-world semantics) -----------------------------

static const float HARNESS_GRAVITY = -9.81f; // matches the transcribed kernel's DEFAULT_GRAVITY
static CollisionWorldStorage* g_collision_world = nullptr;
static int g_queued_script_callbacks = 0;
static int g_event_enter_count = 0;
static int g_event_exit_count = 0;
static int g_node_box_contact_count = 0;
static int g_node_triangle_contact_count = 0;

void InstallHarnessCollisionWorld(CollisionWorldStorage* world)
{
    g_collision_world = world;
}

void ResetHarnessEventCounters()
{
    g_queued_script_callbacks = 0;
    g_event_enter_count = 0;
    g_event_exit_count = 0;
    g_node_box_contact_count = 0;
    g_node_triangle_contact_count = 0;
}

int GetHarnessQueuedScriptCallbackCount() { return g_queued_script_callbacks; }
int GetHarnessEventEnterCount() { return g_event_enter_count; }
int GetHarnessEventExitCount() { return g_event_exit_count; }
int GetHarnessNodeBoxContactCount() { return g_node_box_contact_count; }
int GetHarnessNodeTriangleContactCount() { return g_node_triangle_contact_count; }

void Log(const char* msg) { std::fprintf(stderr, "[log] %s\n", msg); }
void PutActorSystemNotice(std::string const& msg) { std::fprintf(stderr, "[notice] %s\n", msg.c_str()); }

bool IsPlayerActor(const Actor*) { return false; } // no player in the harness
ActorPtr GetPlayerActorHandle() { return ActorPtr(); }
float GetAnalogInputSmoothing() { return 1.0f; }   // io_analog_* CVar defaults
float GetAnalogInputSensitivity() { return 1.0f; }

float GetInputEventValue(int, bool, InputSourceType) { return 0.f; }
bool GetInputEventBoolValueBounce(int, float) { return false; }
bool IsInputEventAnalog(int) { return false; }
bool IsInputEventDefined(int) { return false; }
float GetInputEventBounceTime(int) { return 0.f; }
bool IsFreeCameraActive() { return false; }

bool IsDiagTruckMassEnabled() { return false; }
bool IsRealisticCommandsEnabled() { return false; }
bool IsCycleThruNetActorsEnabled() { return false; }
bool IsPseudoCollisionsEnabled() { return false; }

void ParallelizeTasks(const std::vector<std::function<void()>>& task_funcs)
{
    // The manager runtime smoke is deliberately single-threaded; production
    // task boundaries and ordering remain visible without introducing a race
    // claim into the harness.
    for (const std::function<void()>& task : task_funcs)
        task();
}

Wavefield* GetTerrainWater() { return nullptr; }   // no water body
float GetTerrainGravity() { return HARNESS_GRAVITY; }
float GetTerrainSurfaceHeight(float, float) { return 0.f; }
float GetTerrainSurfaceHeightBelow(float, float, float) { return 0.f; }

// Ground model for the flat plane: the terrain-default 'concrete' entry from
// resources/ground_models.cfg, with the config parser's defaults for the
// fields that entry omits (alpha, strength). solid_ground_level stays 0, so
// primitiveCollision's fluid branch is structurally dead - exactly like dry
// solid ground in the application.
static ground_model_t MakeHarnessGroundModel()
{
    ground_model_t gm = ground_model_t(); // value-initialized: every field zero unless set below
    gm.va = 3.0f;       // adhesion velocity
    gm.ms = 1.2f;       // static friction coefficient
    gm.mc = 0.75f;      // sliding friction coefficient
    gm.t2 = 0.01f;      // hydrodynamic friction
    gm.vs = 6.0f;       // stribeck velocity
    gm.alpha = 2.0f;    // parser default (entry omits it)
    gm.strength = 1.0f; // parser default (entry omits it)
    return gm;
}

static ground_model_t& GetHarnessGroundModel()
{
    static ground_model_t harness_gm = MakeHarnessGroundModel();
    return harness_gm;
}

ground_model_t* GetHarnessCollisionGroundModel()
{
    return &GetHarnessGroundModel();
}

// Transcription of `Collisions::groundCollision` (Collisions.cpp) for a flat
// plane at y=0: getHeightAt() == 0, GetNormalAt() == (0,1,0), no landuse map,
// so the default ground model always applies. The force response itself is
// the REAL production `primitiveCollision` from PrimitiveCollision.cpp.
bool TerrainGroundCollision(node_t* node, float dt)
{
    ground_model_t& harness_gm = GetHarnessGroundModel();
    const float v = 0.0f; // flat plane height
    if (v > node->AbsPosition.y)
    {
        SimVec3 normal = SimVec3(0.0f, 1.0f, 0.0f);
        node->Forces += primitiveCollision(node, node->Velocity, node->mass, normal, dt, &harness_gm, v - node->AbsPosition.y);
        node->nd_last_collision_gm = &harness_gm;
        return true;
    }
    return false;
}

bool TerrainNodeCollision(node_t* node, float dt)
{
    if (g_collision_world == nullptr)
        return false;

    static bool force_camera = false;
    static SimVec3 force_camera_position;
    const bool box_contacted = g_collision_world->nodeCollisionBoxes(
        node, dt, &GetHarnessGroundModel(), force_camera, force_camera_position);
    const bool triangle_contacted = g_collision_world->nodeCollisionTriangles(node, dt);
    if (box_contacted)
        ++g_node_box_contact_count;
    if (triangle_contacted)
        ++g_node_triangle_contact_count;
    return box_contacted || triangle_contacted;
}
bool TerrainIsInsideEventBox(const node_t& node, collision_box_t* cbox)
{
    return g_collision_world != nullptr && g_collision_world->isInside(node.AbsPosition, cbox);
}

void TerrainFindPotentialEventBoxes(Actor* actor, std::vector<collision_box_t*>& out)
{
    if (g_collision_world == nullptr)
    {
        out.clear();
        return;
    }

    g_collision_world->findPotentialEventBoxes(
        actor->ar_evboxes_bounding_box, true, actor->ar_driveable, out);
}

eventsource_t& GetTerrainEventSource(int pos)
{
    if (g_collision_world != nullptr)
        return g_collision_world->getEventSource(pos);

    static eventsource_t dummy;
    return dummy;
}

void RequestActorModify(ActorModifyRequest* rq) { delete rq; } // no message loop; accept and drop
void RequestActorLinking(ActorLinkingRequest* rq) { delete rq; }
void QueueScriptCallback(ScriptCallbackArgs* args)
{
    ++g_queued_script_callbacks;
    delete args;
}
void TriggerScriptEventAsync(scriptEvents event_id, int, int, int, int,
                             std::string, std::string, std::string, std::string)
{
    if (event_id == SE_EVENTBOX_ENTER)
        ++g_event_enter_count;
    else if (event_id == SE_EVENTBOX_EXIT)
        ++g_event_exit_count;
}

void PutInfoSystemNotice(std::string const& msg, std::string const&)
{
    std::fprintf(stderr, "[info] %s\n", msg.c_str());
}

// --- 2. Out-of-line structure members ---------------------------------------
// (V-71: now provided by the production SimData.cpp, which joined the
// standalone library - no duplicates here. Only members whose defining TU is
// still application-only remain:)

// TyrePressure.cpp is application-side (input events, UI); the constructor is
// just member init, needed because `Actor::Actor` value-constructs the member.
TyrePressure::TyrePressure(ActorPtr a) : m_actor(a) {}

// --- 3. Abort stubs ---------------------------------------------------------

static void StubAbort(const char* symbol)
{
    std::fprintf(stderr, "FATAL: harness stub reached: %s\n", symbol);
    std::abort();
}

// (V-70: the nine relocatable Actor members now come from the production TUs
// ActorForcesEuler.cpp and ActorSlideNode.cpp - no stubs.)

#ifdef TL_HARNESS_GET_ACTOR_BY_ID_STUB
// Legacy force-loop targets do not otherwise pull ActorManager.cpp from the
// static archive. Keep their narrow link surface while the dedicated manager
// smoke links and executes the production implementation instead.
const ActorPtr& ActorManager::GetActorById(ActorInstanceID_t)
{
    StubAbort("ActorManager::GetActorById");
    static const ActorPtr null_handle;
    return null_handle;
}
#endif

// Buoyance's destructor is defined in the application-side Buoyance.cpp; the
// emitted ~Actor references it (m_buoyance member), though it never runs -
// the harness never destroys an Actor and never constructs a Buoyance.
Buoyance::~Buoyance() {}

// Subsystem methods null-guarded for ground vehicles:
void Airbrake::applyForce() { StubAbort("Airbrake::applyForce"); }
void Airbrake::updatePosition(float) { StubAbort("Airbrake::updatePosition"); }
void Airfoil::getparams(float, float, float, float*, float*, float*) { StubAbort("Airfoil::getparams"); }
void Buoyance::computeNodeForce(BuoyCachedNode*, BuoyCachedNode*, BuoyCachedNode*, int, float) { StubAbort("Buoyance::computeNodeForce"); }
float Engine::getCrankFactor() { StubAbort("Engine::getCrankFactor"); return 0.f; }
float Engine::getTorque() { StubAbort("Engine::getTorque"); return 0.f; }
float Engine::getTurboPSI() { StubAbort("Engine::getTurboPSI"); return 0.f; }
void Engine::setAcc(float) { StubAbort("Engine::setAcc"); }
void Engine::shift(int) { StubAbort("Engine::shift"); }
float Engine::getAcc() { StubAbort("Engine::getAcc"); return 0.f; }
int Engine::getGear() { StubAbort("Engine::getGear"); return 0; }
float Screwprop::getRudder() { StubAbort("Screwprop::getRudder"); return 0.f; }
float Screwprop::getThrottle() { StubAbort("Screwprop::getThrottle"); return 0.f; }
std::string Differential::GetDifferentialTypeName() { StubAbort("Differential::GetDifferentialTypeName"); return ""; }
void Engine::setHydroPump(float) { StubAbort("Engine::setHydroPump"); }
void Engine::setPrime(bool) { StubAbort("Engine::setPrime"); }
void Engine::setWheelSpin(float) { StubAbort("Engine::setWheelSpin"); }
void Engine::stopEngine() { StubAbort("Engine::stopEngine"); }
void Engine::UpdateEngine(float, int) { StubAbort("Engine::UpdateEngine"); }
void Engine::setTCaseRatio(float) { StubAbort("Engine::setTCaseRatio"); }
void FlexAirfoil::updateForces() { StubAbort("FlexAirfoil::updateForces"); }
void Replay::onPhysicsStep() { StubAbort("Replay::onPhysicsStep"); }
void Screwprop::updateForces(int) { StubAbort("Screwprop::updateForces"); }
bool Wavefield::IsUnderWater(Vec3) { StubAbort("Wavefield::IsUnderWater"); return false; }
void Actor::importLightStateMask(BitMask_t) { StubAbort("Actor::importLightStateMask"); }

} // namespace RoR
