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

#include "ActorNotify.h"

#include "Application.h"
#include "Console.h"
#include "GameContext.h"
#include "ScriptEngine.h"

void RoR::PutActorSystemNotice(std::string const& msg)
{
    App::GetConsole()->putMessage(Console::CONSOLE_MSGTYPE_ACTOR, Console::CONSOLE_SYSTEM_NOTICE, msg);
}

void RoR::PutInfoSystemNotice(std::string const& msg, std::string const& icon)
{
    App::GetConsole()->putMessage(Console::CONSOLE_MSGTYPE_INFO, Console::CONSOLE_SYSTEM_NOTICE, msg, icon);
}

void RoR::PutInfoSystemWarning(std::string const& msg, std::string const& icon)
{
    App::GetConsole()->putMessage(Console::CONSOLE_MSGTYPE_INFO, Console::CONSOLE_SYSTEM_WARNING, msg, icon);
}

void RoR::PutInfoSystemError(std::string const& msg, std::string const& icon)
{
    App::GetConsole()->putMessage(Console::CONSOLE_MSGTYPE_INFO, Console::CONSOLE_SYSTEM_ERROR, msg, icon);
}

void RoR::PutActorSystemError(std::string const& msg)
{
    App::GetConsole()->putMessage(Console::CONSOLE_MSGTYPE_ACTOR, Console::CONSOLE_SYSTEM_ERROR, msg);
}

void RoR::RequestActorDelete(ActorPtr* actor)
{
    App::GetGameContext()->PushMessage(Message(MSG_SIM_DELETE_ACTOR_REQUESTED, static_cast<void*>(actor)));
}

void RoR::RequestActorSpawn(ActorSpawnRequest* rq)
{
    App::GetGameContext()->PushMessage(Message(MSG_SIM_SPAWN_ACTOR_REQUESTED, (void*)rq));
}

void RoR::TriggerScriptEventAsync(scriptEvents type, int arg1, int arg2ex, int arg3ex,
                                  int arg4ex, std::string arg5ex, std::string arg6ex,
                                  std::string arg7ex, std::string arg8ex)
{
    TRIGGER_EVENT_ASYNC(type, arg1, arg2ex, arg3ex, arg4ex, arg5ex, arg6ex, arg7ex, arg8ex);
}

void RoR::RequestActorModify(ActorModifyRequest* rq)
{
    App::GetGameContext()->PushMessage(Message(MSG_SIM_MODIFY_ACTOR_REQUESTED, (void*)rq));
}

void RoR::RequestActorLinking(ActorLinkingRequest* rq)
{
    App::GetGameContext()->PushMessage(Message(MSG_SIM_ACTOR_LINKING_REQUESTED, rq));
}

void RoR::QueueScriptCallback(ScriptCallbackArgs* args)
{
    App::GetGameContext()->PushMessage(Message(MSG_SIM_SCRIPT_CALLBACK_QUEUED, (void*)args));
}
