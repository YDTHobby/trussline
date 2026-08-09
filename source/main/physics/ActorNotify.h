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
#include "ScriptEvents.h"

#include <string>

namespace RoR {

class Actor;
struct ActorModifyRequest;
struct ActorLinkingRequest;
struct ActorSpawnRequest;
struct ScriptCallbackArgs;

/// Outbound application adapters: everything the simulation reports or asks the
/// game loop to do. Declared on their own so simulation sources need neither the
/// console header nor the game-context message loop, and so a harness can
/// substitute them. A solver dependency guard enforces that; keep this header
/// free of both.

/// Redeclaration of the application-wide logger (the application umbrella
/// declares the same function); here so simulation sources can log without it.
void Log(const char* msg);

/// Posts an actor-scoped console system notice.
void PutActorSystemNotice(std::string const& msg);

/// Posts an info-scoped console system notice, with the console's optional icon.
void PutInfoSystemNotice(std::string const& msg, std::string const& icon = "");

/// Posts an info-scoped console system warning, with the console's optional icon.
void PutInfoSystemWarning(std::string const& msg, std::string const& icon = "");

/// Posts an info-scoped console system error, with the console's optional icon.
void PutInfoSystemError(std::string const& msg, std::string const& icon = "");

/// Posts an actor-scoped console system error.
void PutActorSystemError(std::string const& msg);

/// Queues `MSG_SIM_MODIFY_ACTOR_REQUESTED`; ownership of `rq` passes to the loop.
void RequestActorModify(ActorModifyRequest* rq);

/// Queues `MSG_SIM_ACTOR_LINKING_REQUESTED`; ownership of `rq` passes to the loop.
void RequestActorLinking(ActorLinkingRequest* rq);

/// Queues `MSG_SIM_SCRIPT_CALLBACK_QUEUED`; ownership of `args` passes to the loop.
/// Physics tasks must never invoke script callbacks synchronously.
void QueueScriptCallback(ScriptCallbackArgs* args);

/// Queues `MSG_SIM_DELETE_ACTOR_REQUESTED`; ownership of the heap-allocated
/// handle passes to the loop.
void RequestActorDelete(ActorPtr* actor);

/// Queues `MSG_SIM_SPAWN_ACTOR_REQUESTED`; ownership of `rq` passes to the loop.
void RequestActorSpawn(ActorSpawnRequest* rq);

/// Asynchronously invokes the script event callback; same contract (and same
/// no-op-without-AngelScript behavior) as `TRIGGER_EVENT_ASYNC`, whose header
/// drags in the whole scripting stack.
void TriggerScriptEventAsync(scriptEvents type, int arg1, int arg2ex = 0, int arg3ex = 0,
                             int arg4ex = 0, std::string arg5ex = "", std::string arg6ex = "",
                             std::string arg7ex = "", std::string arg8ex = "");

} // namespace RoR
