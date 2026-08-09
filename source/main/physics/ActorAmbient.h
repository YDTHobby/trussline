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

#pragma once

#include "ForwardDeclarations.h"
#include "InputSourceType.h" // the standalone-safe input contract, not the OIS-backed engine

#ifdef TL_SOLVER_STANDALONE
#   include "OgreFwd.h"
#else
#   include <OgrePrerequisites.h> // Ogre::Vector3 is a typedef, not a class; this is its canonical forward declaration
#endif

#include <functional>
#include <string>
#include <vector>

namespace RoR {

class Actor;
class Wavefield;
struct collision_box_t;
struct eventsource_t;
struct ground_model_t;
struct node_t;

/// Inbound application adapters: ambient state the simulation reads but does not
/// own. Declared on their own so simulation sources need neither the application
/// umbrella nor the game context, and so a harness can substitute them. Each is a
/// direct read at the point of call — no caching, so read timing is unchanged.
/// A solver dependency guard enforces that; keep this header free of both.

/// Is this the actor the local player currently controls?
bool IsPlayerActor(const Actor* actor);

/// The player-controlled actor handle itself, for callers that need more than
/// identity (may be null).
ActorPtr GetPlayerActorHandle();

/// Raw `io_analog_smoothing` CVar value. Callers clamp it themselves.
float GetAnalogInputSmoothing();

/// Raw `io_analog_sensitivity` CVar value. Callers clamp it themselves.
float GetAnalogInputSensitivity();

/// Local player input. `Actor` reaches these only after deciding the actor is
/// player-controlled and the camera is not free-look, and only when no
/// simulated value exists for the event — so a harness that drives actors
/// through `ar_actor_event_simulated_values` never reaches them at all.
float GetInputEventValue(int event_id, bool pure, InputSourceType value_source);
bool GetInputEventBoolValueBounce(int event_id, float time = 0.2f); // default mirrors InputEngine's
bool IsInputEventAnalog(int event_id);
bool IsInputEventDefined(int event_id);
float GetInputEventBounceTime(int event_id);

/// Is the free-look camera behaviour active? Detaching the camera from the
/// vehicle suppresses non-simulated input.
bool IsFreeCameraActive();

/// Main viewport camera near-clip plane, changed when the player enters or
/// leaves a cab interior.
void SetCameraNearClipDistance(float dist);

/// Simulation-facing CVar reads. Raw values; callers interpret them.
bool IsDiagTruckMassEnabled();
bool IsSpawnRunning();
bool IsReduceShadowsEnabled();
float GetBlinkLockRange();
bool IsMultiplayerConnected();
bool IsActorDumpEnabled();
bool IsReplayEnabled();
int GetReplayLength();
bool IsRealisticCommandsEnabled();
bool IsCycleThruNetActorsEnabled();
int GetSkidmarksMode();
bool IsAsyncPhysicsEnabled();
bool IsPseudoCollisionsEnabled();

/// Digital input event read, used by the simulation-pace controls. Same
/// caveat as the analog reads above: a harness never reaches it.
bool GetInputEventBoolValue(int event_id);

/// Is a race currently running? Simulation-speed controls are suppressed
/// during one so a race cannot be won by fast-forwarding.
bool IsRaceInProgress();

/// Runs a batch of tasks on the application's general worker pool and waits
/// for all of them. This is NOT the dedicated single-worker simulation pool
/// `ActorManager` owns; it is the shared pool used to fan actor updates out.
void ParallelizeTasks(const std::vector<std::function<void()>>& task_funcs);

/// Registers a freshly spawned actor's renderer half with the graphics scene.
void RegisterGfxActor(GfxActor* gfx_actor);

/// Mod-cache lookups performed while spawning. Each is a pass-through.
CacheEntryPtr GetCacheEntryByNumber(int number);
CacheEntryPtr FindCacheEntryByFilename(std::string const& filename);
CacheEntryPtr FetchSkinByName(std::string const& name);
void LoadCacheResource(CacheEntryPtr& entry);

/// Unloads every script unit associated with this actor. The whole loop lives
/// application-side because iterating script units needs the scripting stack.
void UnloadActorScripts(const Actor* actor);

/// Renderer object teardown. `Actor::dispose()` releases scene objects created
/// for it during spawn; which scene owns them is the application's business.
void DestroySceneNode(Ogre::SceneNode* node);
void DestroyEntityByName(std::string const& name);
void DestroyBillboardSet(Ogre::BillboardSet* bbs);
void DestroyLight(Ogre::Light* light);

/// Terrain and collision-world access. Each of these is a pass-through to the
/// same terrain call the simulation used to reach through the game context, made
/// at the same point in the same order — nothing is hoisted out of a loop or
/// cached across substeps. That is deliberate: the physics loop reads terrain
/// per substep, and turning that into one hoisted reference would only be safe
/// if terrain provably cannot change mid-loop, which has not been established.
Wavefield* GetTerrainWater();
float GetTerrainGravity();
bool TerrainGroundCollision(node_t* node, float dt);
bool TerrainNodeCollision(node_t* node, float dt);
bool TerrainIsInsideEventBox(const node_t& node, collision_box_t* cbox);
void TerrainFindPotentialEventBoxes(Actor* actor, std::vector<collision_box_t*>& out_boxes);
eventsource_t& GetTerrainEventSource(int pos);
float GetTerrainHeightAt(float x, float z);
float GetTerrainSurfaceHeight(float x, float z);
float GetTerrainSurfaceHeightBelow(float x, float z, float height);
bool TerrainCollisionCorrect(Ogre::Vector3* refpos, bool envoke_script_callbacks);
bool TerrainIsInside(Ogre::Vector3 pos, collision_box_t* cbox, float border);
ground_model_t* GetTerrainGroundModelByString(std::string const& name);
ground_model_t* GetTerrainDefaultGroundModel();

} // namespace RoR
