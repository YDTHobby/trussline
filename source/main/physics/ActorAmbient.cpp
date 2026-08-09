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

#include "ActorAmbient.h"

#include "Actor.h" // complete type: returning ActorPtr instantiates its AddRef/Release here
#include "Application.h"
#include "CacheSystem.h"
#include "CameraManager.h"
#include "Collisions.h"
#include "GameContext.h"
#include "GfxScene.h"
#include "InputEngine.h"
#include "ScriptEngine.h"
#include "Terrain.h"
#include "ThreadPool.h"

#include <Ogre.h>

bool RoR::IsPlayerActor(const Actor* actor)
{
    return actor == App::GetGameContext()->GetPlayerActor().GetRef();
}

RoR::ActorPtr RoR::GetPlayerActorHandle()
{
    return App::GetGameContext()->GetPlayerActor();
}

float RoR::GetAnalogInputSmoothing()
{
    return App::io_analog_smoothing->getFloat();
}

float RoR::GetAnalogInputSensitivity()
{
    return App::io_analog_sensitivity->getFloat();
}

RoR::Wavefield* RoR::GetTerrainWater()
{
    return App::GetGameContext()->GetTerrain()->getWater();
}

float RoR::GetTerrainGravity()
{
    return App::GetGameContext()->GetTerrain()->getGravity();
}

bool RoR::TerrainGroundCollision(node_t* node, float dt)
{
    return App::GetGameContext()->GetTerrain()->GetCollisions()->groundCollision(node, dt);
}

bool RoR::TerrainNodeCollision(node_t* node, float dt)
{
    return App::GetGameContext()->GetTerrain()->GetCollisions()->nodeCollision(node, dt);
}

bool RoR::TerrainIsInsideEventBox(const node_t& node, collision_box_t* cbox)
{
    // Same call as before, including `isInside`'s default zero border.
    return App::GetGameContext()->GetTerrain()->GetCollisions()->isInside(node.AbsPosition, cbox);
}

void RoR::TerrainFindPotentialEventBoxes(Actor* actor, std::vector<collision_box_t*>& out_boxes)
{
    App::GetGameContext()->GetTerrain()->GetCollisions()->findPotentialEventBoxes(actor, out_boxes);
}

RoR::eventsource_t& RoR::GetTerrainEventSource(int pos)
{
    // `Collisions::getEventSource` asserts its index; that assertion now compiles
    // in this file instead of the caller's, under the same build configuration.
    return App::GetGameContext()->GetTerrain()->GetCollisions()->getEventSource(pos);
}

float RoR::GetTerrainHeightAt(float x, float z)
{
    return App::GetGameContext()->GetTerrain()->getHeightAt(x, z);
}

float RoR::GetTerrainSurfaceHeight(float x, float z)
{
    return App::GetGameContext()->GetTerrain()->GetCollisions()->getSurfaceHeight(x, z);
}

float RoR::GetTerrainSurfaceHeightBelow(float x, float z, float height)
{
    return App::GetGameContext()->GetTerrain()->GetCollisions()->getSurfaceHeightBelow(x, z, height);
}

bool RoR::TerrainCollisionCorrect(Ogre::Vector3* refpos, bool envoke_script_callbacks)
{
    return App::GetGameContext()->GetTerrain()->GetCollisions()->collisionCorrect(refpos, envoke_script_callbacks);
}

bool RoR::TerrainIsInside(Ogre::Vector3 pos, collision_box_t* cbox, float border)
{
    return App::GetGameContext()->GetTerrain()->GetCollisions()->isInside(pos, cbox, border);
}

RoR::ground_model_t* RoR::GetTerrainGroundModelByString(std::string const& name)
{
    return App::GetGameContext()->GetTerrain()->GetCollisions()->getGroundModelByString(name);
}

RoR::ground_model_t* RoR::GetTerrainDefaultGroundModel()
{
    return App::GetGameContext()->GetTerrain()->GetCollisions()->defaultgm;
}

float RoR::GetInputEventValue(int event_id, bool pure, InputSourceType value_source)
{
    return App::GetInputEngine()->getEventValue(event_id, pure, value_source);
}

bool RoR::GetInputEventBoolValueBounce(int event_id, float time)
{
    return App::GetInputEngine()->getEventBoolValueBounce(event_id, time);
}

bool RoR::IsInputEventAnalog(int event_id)
{
    return App::GetInputEngine()->isEventAnalog(event_id);
}

bool RoR::IsInputEventDefined(int event_id)
{
    return App::GetInputEngine()->isEventDefined(event_id);
}

float RoR::GetInputEventBounceTime(int event_id)
{
    return App::GetInputEngine()->getEventBounceTime(event_id);
}

bool RoR::IsFreeCameraActive()
{
    return App::GetCameraManager()->GetCurrentBehavior() == CameraManager::CAMERA_BEHAVIOR_FREE;
}

void RoR::SetCameraNearClipDistance(float dist)
{
    App::GetCameraManager()->GetCamera()->setNearClipDistance(dist);
}

bool RoR::IsDiagTruckMassEnabled()
{
    return App::diag_truck_mass->getBool();
}

bool RoR::IsSpawnRunning()
{
    return App::sim_spawn_running->getBool();
}

bool RoR::IsReduceShadowsEnabled()
{
    return App::gfx_reduce_shadows->getBool();
}

float RoR::GetBlinkLockRange()
{
    return App::io_blink_lock_range->getFloat();
}

bool RoR::IsMultiplayerConnected()
{
    return App::mp_state->getEnum<MpState>() == MpState::CONNECTED;
}

bool RoR::IsActorDumpEnabled()
{
    return App::diag_actor_dump->getBool();
}

bool RoR::IsReplayEnabled()
{
    return App::sim_replay_enabled->getBool();
}

int RoR::GetReplayLength()
{
    return App::sim_replay_length->getInt();
}

bool RoR::IsRealisticCommandsEnabled()
{
    return App::sim_realistic_commands->getBool();
}

bool RoR::IsCycleThruNetActorsEnabled()
{
    return App::mp_cyclethru_net_actors->getBool();
}

int RoR::GetSkidmarksMode()
{
    return App::gfx_skidmarks_mode->getInt();
}

bool RoR::IsAsyncPhysicsEnabled()
{
    return App::app_async_physics->getBool();
}

bool RoR::IsPseudoCollisionsEnabled()
{
    return App::mp_pseudo_collisions->getBool();
}

bool RoR::GetInputEventBoolValue(int event_id)
{
    return App::GetInputEngine()->getEventBoolValue(event_id);
}

bool RoR::IsRaceInProgress()
{
    return App::GetGameContext()->GetRaceSystem().IsRaceInProgress();
}

void RoR::ParallelizeTasks(const std::vector<std::function<void()>>& task_funcs)
{
    App::GetThreadPool()->Parallelize(task_funcs);
}

void RoR::RegisterGfxActor(GfxActor* gfx_actor)
{
    App::GetGfxScene()->RegisterGfxActor(gfx_actor);
}

RoR::CacheEntryPtr RoR::GetCacheEntryByNumber(int number)
{
    return App::GetCacheSystem()->GetEntryByNumber(number);
}

RoR::CacheEntryPtr RoR::FindCacheEntryByFilename(std::string const& filename)
{
    // Same arguments as the caller used: actor content, exact match.
    return App::GetCacheSystem()->FindEntryByFilename(LT_AllBeam, /*partial:*/false, filename);
}

RoR::CacheEntryPtr RoR::FetchSkinByName(std::string const& name)
{
    return App::GetCacheSystem()->FetchSkinByName(name);
}

void RoR::LoadCacheResource(CacheEntryPtr& entry)
{
    App::GetCacheSystem()->LoadResource(entry);
}

void RoR::UnloadActorScripts(const Actor* actor)
{
#ifdef USE_ANGELSCRIPT
    std::vector<ScriptUnitID_t> unload_list;
    for (auto& pair : App::GetScriptEngine()->getScriptUnits())
    {
        if (pair.second.associatedActor == actor)
            unload_list.push_back(pair.first);
    }
    for (ScriptUnitID_t id : unload_list)
    {
        App::GetScriptEngine()->unloadScript(id);
    }
#endif // USE_ANGELSCRIPT
}

void RoR::DestroySceneNode(Ogre::SceneNode* node)
{
    App::GetGfxScene()->GetSceneManager()->destroySceneNode(node);
}

void RoR::DestroyEntityByName(std::string const& name)
{
    // By name, matching the original call: `destroyEntity(Entity*)` and
    // `destroyEntity(const String&)` are different overloads and the caller
    // used the latter.
    App::GetGfxScene()->GetSceneManager()->destroyEntity(name);
}

void RoR::DestroyBillboardSet(Ogre::BillboardSet* bbs)
{
    App::GetGfxScene()->GetSceneManager()->destroyBillboardSet(bbs);
}

void RoR::DestroyLight(Ogre::Light* light)
{
    App::GetGfxScene()->GetSceneManager()->destroyLight(light);
}
