/*
    This source file is part of Rigs of Rods
    Copyright 2005-2012 Pierre-Michel Ricordel
    Copyright 2007-2012 Thomas Fischer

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

/// @file
/// @author Thomas Fischer (thomas{AT}thomasfischer{DOT}biz)
/// @date   24th of August 2009

#pragma once

#ifndef TL_SOLVER_STANDALONE
#   include "Application.h"
#   include "CmdKeyInertiaConfig.h" // owns OGRE splines; its member and getter are guarded below
#   include "Network.h"
#endif
// RoRnet.h defines the wire protocol's data structures and depends on nothing
// but BitFlags.h - no SocketW, no sockets. Include it directly rather than
// relying on Network.h, whose entire body sits inside #ifdef USE_SOCKETW.
//
// Several declarations below use RoRnet:: types *outside* any guard (see
// AddStreamMismatch, CheckNetworkStreamsOk and friends), so without SocketW the
// header simply never arrived and this file failed 72 times over. That is a
// latent bug rather than an Android one: a desktop build with ROR_USE_SOCKETW
// off breaks in exactly the same way.
#include "RoRnet.h"
#include "RigDef_Prerequisites.h"
#include "ScriptEvents.h"
#include "SimData.h"
#include "SimTimer.h"
#include "ThreadPool.h"

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <atomic>

namespace RoR {

/// @addtogroup Physics
/// @{

/// Builds and manages softbody actors (physics on background thread, networking)
class ActorManager
{
#ifdef TL_SOLVER_STANDALONE
    friend struct HarnessActorManagerAccess; // android/solver/production_manager_smoke.cpp
#endif
public:

    typedef std::vector<FreeForce> FreeForceVec_t;

    ActorManager();
    ~ActorManager();

    /// @name Actor lifetime
    /// @{
    ActorPtr       CreateNewActor(ActorSpawnRequest rq, RigDef::DocumentPtr def);
    void           DeleteActorInternal(ActorPtr actor); //!< Do not call directly; use `GameContext::DeleteActor()`
    /// @}

    /// @name Actor lookup
    /// @{
    const ActorPtr& GetActorById(ActorInstanceID_t actor_id);
    const ActorPtr& GetActorByNetworkLinks(int source_id, int stream_id);
    ActorPtr        FindActorInsideBox(Collisions* collisions, const std::string& inst, const std::string& box);
    const ActorPtr& FetchNextVehicleOnList(ActorPtr player, ActorPtr prev_player);
    const ActorPtr& FetchPreviousVehicleOnList(ActorPtr player, ActorPtr prev_player);
    const ActorPtr& FetchRescueVehicle();
    ActorInstanceID_t GetActorNextInstanceId() { return m_actor_next_instance_id++; } //!< Script proxy: `game.getActorNextInstanceId()`
    /// @}

    /// @name Free forces
    /// @{
    void           AddFreeForce(FreeForceRequest* rq);
    void           ModifyFreeForce(FreeForceRequest* rq);
    void           RemoveFreeForce(FreeForceID_t id);
    bool           FindFreeForce(FreeForceID_t id, FreeForceVec_t::iterator& out_itor);
    FreeForceID_t  GetFreeForceNextId() { return m_free_force_next_id++; } //!< Script proxy: `game.getFreeForceNextId()`
    FreeForceVec_t& GetFreeForces() { return m_free_forces; }
    /// @}

    void           UpdateActors(ActorPtr player_actor);
    void           SyncWithSimThread();

    /// @name Frame-cost telemetry (ROADMAP 6.4 / V-157)
    ///
    /// The three-point resolution sweep showed CPU and GPU costs *summing*
    /// rather than overlapping, and attributed ~23.4 ms/frame to one vehicle -
    /// but by inference, from the shape of a curve, not from a clock. These two
    /// numbers make that split directly observable: how long the solver actually
    /// took, and how long the render thread then sat waiting for it. A large
    /// sync wait is the signature of a serialized frame.
    /// @{
    float          GetLastPhysicsMs()  const { return m_last_physics_ms.load(std::memory_order_relaxed); }
    float          GetLastSyncWaitMs() const { return m_last_sync_wait_ms.load(std::memory_order_relaxed); }
    /// @}
    void           UpdatePhysicsSimulation();
    void           WakeUpAllActors();
    void           SendAllActorsSleeping();
    void           SetTrucksForcedAwake(bool forced)       { m_forced_awake = forced; };
    bool           AreTrucksForcedAwake() const            { return m_forced_awake; }
    void           SetSimulationSpeed(float speed)         { m_simulation_speed = std::max(0.0f, speed); };
    float          GetSimulationSpeed() const              { return m_simulation_speed; };
    bool           IsSimulationPaused() const              { return m_simulation_paused; }
    void           SetSimulationPaused(bool v)             { m_simulation_paused = v; }
    float          GetTotalTime() const                    { return m_total_sim_time; }
#ifndef TL_SOLVER_STANDALONE
    RoR::CmdKeyInertiaConfig& GetInertiaConfig()           { return m_inertia_config; }
#endif


    void           CleanUpSimulation(); //!< Call this after simulation loop finishes.

    void           RepairActor(Collisions* collisions, const std::string& inst, const std::string& box, bool keepPosition = false);
    void           UpdateSleepingState(ActorPtr player_actor, float dt);


    void           UpdateInputEvents(float dt);
    RigDef::DocumentPtr   FetchActorDef(RoR::ActorSpawnRequest& rq);
    // Truck file handling
    void                  ExportActorDef(RigDef::DocumentPtr def, std::string filename, std::string rg_name);

    /// @name Networking
    /// @{
#ifdef USE_SOCKETW
    void           HandleActorStreamData(std::vector<RoR::NetRecvPacket> packet);
#endif
    unsigned long  GetNetTime() { return m_net_timer.getMilliseconds(); };
    int            GetNetTimeOffset(int sourceid);
    void           UpdateNetTimeOffset(int sourceid, int offset);
    void           AddStreamMismatch(RoRnet::ActorStreamRegister* reg);
    void           RetryFailedStreamRegistrations(ScriptEventArgs* args);
    void           RequestSpawnRemoteActor(RoRnet::ActorStreamRegister* reg, const CacheEntryPtr& cache_entry, const RoRnet::UserInfo& userinfo, BitMask_t peeropts);
    RoRnet::UiStreamsHealth CheckNetworkStreamsOk(int sourceid);
    RoRnet::UiStreamsHealth CheckNetRemoteStreamsOk(int sourceid);
    /// @}

    // Savegames (defined in Savegame.cpp)

    bool           LoadScene(std::string filename);
    bool           SaveScene(std::string filename);
#ifndef TL_SOLVER_STANDALONE
    void           RestoreSavedState(ActorPtr actor, rapidjson::Value const& j_entry);
#endif

    ActorPtrVec& GetActors() { return m_actors; };
    std::vector<ActorPtr> GetLocalActors();

    std::pair<ActorPtr, float> GetNearestActor(SimVec3 position);

    std::map<beam_t*, std::pair<ActorPtr, ActorPtr>> inter_actor_links;
    bool AreActorsDirectlyLinked(const ActorPtr& a1, const ActorPtr& a2);

    static const ActorPtr ACTORPTR_NULL; // Dummy value to be returned as const reference.

private:

    bool           CheckActorCollAabbIntersect(int a, int b);    //!< Returns whether or not the bounding boxes of truck a and truck b intersect. Based on the truck collision bounding boxes.
    bool           PredictActorCollAabbIntersect(int a, int b);  //!< Returns whether or not the bounding boxes of truck a and truck b might intersect during the next framestep. Based on the truck collision bounding boxes.
    void           RemoveStreamSource(int sourceid);
    void           RemoveStream(int sourceid, int streamid);
    void           RecursiveActivation(int j, std::vector<bool>& visited);
    void           ForwardCommands(ActorPtr source_actor); //!< Fowards things to trailers
    void           UpdateTruckFeatures(ActorPtr vehicle, float dt);
    void           CalcFreeForces();                             //!< Apply FreeForces - intentionally as a separate pass over all actors
    void           LaunchPhysicsSimulationTask();                //!< Queue the fixed-step solver loop on its dedicated worker

    // Networking
    std::map<int, std::set<int>> m_stream_mismatches; //!< Networking: A set of streams without a corresponding actor in the actor-array for each stream source
    std::vector<RoRnet::ActorStreamRegister> m_stream_mismatched_regs; //!< Networking: Remember mismatched stream regs to re-process after downloading the missing mods.
    std::map<int, int>  m_stream_time_offsets;       //!< Networking: A network time offset for each stream source
    SimTimer            m_net_timer; //!< Same steady-clock reset/read contract as the `Ogre::Timer` it replaces (see V-39)

    // Physics
    ActorPtrVec         m_actors;                         //!< Use `MSG_SIM_{SPAWN/DELETE}_ACTOR_REQUESTED`
    ActorInstanceID_t   m_actor_next_instance_id          = 1;     //!< Unique sequential ID for each Actor
    bool                m_forced_awake           = false; //!< disables sleep counters
    int                 m_physics_steps          = 0;
    float               m_dt_remainder           = 0.f;   //!< Keeps track of the rounding error in the time step calculation
    float               m_simulation_speed       = 1.f;   //!< slow motion < 1.0 < fast motion
    float               m_last_simulation_speed  = 0.1f;  //!< previously used time ratio between real time (evt.timeSinceLastFrame) and physics time ('dt' used in calcPhysics)
    float               m_simulation_time        = 0.f;   //!< Amount of time the physics simulation is going to be advanced
    bool                m_simulation_paused      = false;
    bool                m_physics_step_limit_active = false; //!< Suppresses repeated warnings while dropping excess fast-forward time
    float               m_total_sim_time         = 0.f;
    FreeForceVec_t      m_free_forces;                    //!< Global forces added ad-hoc by scripts
    FreeForceID_t       m_free_force_next_id     = 0;     //!< Unique ID for each FreeForce

    // Utils
    std::unique_ptr<ThreadPool> m_sim_thread_pool;
    std::shared_ptr<Task>       m_sim_task;
    std::atomic<float>          m_last_physics_ms{0.f};   //!< Written by the sim thread, read by the render thread.
    std::atomic<float>          m_last_sync_wait_ms{0.f}; //!< Render thread's stall on `SyncWithSimThread`.
#ifndef TL_SOLVER_STANDALONE
    RoR::CmdKeyInertiaConfig    m_inertia_config;
#endif
};

/// @} // addtogroup Physics

} // namespace RoR
