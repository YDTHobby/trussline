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

#include "DiscordRpc.h"

#include "AppContext.h"

#ifdef USE_DISCORD_RPC
#include <discord_rpc.h>
#endif

using namespace RoR;

void DiscordRpc::Init()
{
#ifdef USE_DISCORD_RPC
    if(App::io_discord_rpc->getBool())
    {
        // The inherited application ID belongs to the upstream project and
        // makes Discord display upstream branding even if our local strings
        // are clean. Stay disabled until Trussline owns an application ID.
        LOG("[Trussline|Discord] Rich Presence disabled: no Trussline application ID is configured.");
        App::io_discord_rpc->setVal(false);
    }
#endif
}

void DiscordRpc::UpdatePresence()
{
#ifdef USE_DISCORD_RPC
    if(m_initialized && App::io_discord_rpc->getBool())
    {
        char buffer[256];
        DiscordRichPresence discordPresence;
        memset(&discordPresence, 0, sizeof(discordPresence));
        if (App::mp_state->getEnum<MpState>() == MpState::CONNECTED)
        {
            discordPresence.state = "Playing online";
            sprintf(buffer, "On server: %s:%d  on terrain: %s",
                    RoR::App::mp_server_host->getStr().c_str(),
                    RoR::App::mp_server_port->getInt(),
                    RoR::App::sim_terrain_gui_name->getStr().c_str());
        }
        else
        {
            discordPresence.state = "Playing singleplayer";
            sprintf(buffer, "On terrain: %s", RoR::App::sim_terrain_gui_name->getStr().c_str());
        }
        discordPresence.details = buffer;
        discordPresence.startTimestamp = time(0);
        Discord_UpdatePresence(&discordPresence);
    }
#endif
}

void DiscordRpc::Shutdown()
{
#ifdef USE_DISCORD_RPC
    if (m_initialized)
    {
        Discord_Shutdown();
        m_initialized = false;
    }
#endif
}
