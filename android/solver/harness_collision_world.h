/*
    Harness-only installation and observation hooks for the extracted
    production collision world.

    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

namespace RoR
{

class CollisionWorldStorage;
struct ground_model_t;

void InstallHarnessCollisionWorld(CollisionWorldStorage* world);
void ResetHarnessEventCounters();
int GetHarnessQueuedScriptCallbackCount();
int GetHarnessEventEnterCount();
int GetHarnessEventExitCount();
int GetHarnessNodeBoxContactCount();
int GetHarnessNodeTriangleContactCount();
ground_model_t* GetHarnessCollisionGroundModel();

} // namespace RoR
