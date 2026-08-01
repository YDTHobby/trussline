/*
    This source file is part of Trussline, a fork of Rigs of Rods.

    Trussline is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.

    Trussline is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with Trussline. If not, see <http://www.gnu.org/licenses/>.
*/

/// @file
/// @brief Android link stub for OIS. THERE IS NO INPUT HERE.
///
/// D-006 removes OIS on Android: it is a desktop input library with no Android
/// backend. The superbuild installs its *headers* so the shared code compiles -
/// RoR is written against OIS types, notably 152 keycodes that input.map
/// bindings are parsed onto - but the library itself is never built.
///
/// That leaves a small, precisely known set of symbols the linker still wants.
/// This file provides them and nothing more. It is scaffolding for ROADMAP
/// § 2.2's "a stub satisfies the linker now"; the real implementation is
/// Phase 5, over GameActivity and the Game Controller library.
///
/// The whole file is a lie the linker accepts, so it is written to be a loud
/// one. Every entry point announces itself the first time it is called, because
/// the failure mode to avoid is a build that launches, accepts no input, and
/// gives no clue why. `createInputSystem` returning nullptr is the honest
/// answer to "give me an input system" on a platform where there is not one.
///
/// The symbol list below is not a guess - it is exactly what `ld.lld` reported
/// as undefined once everything else linked. If it grows, that means new code
/// started calling into OIS, which is worth noticing rather than silently
/// accommodating.

#include "Application.h"

#include <OIS.h>

#include <string>

namespace {

/// Log once per distinct call site. Repeating every frame would bury the log.
void StubNotice(const char* what)
{
    static std::set<std::string> s_seen;
    if (s_seen.insert(what).second)
    {
        RoR::LogFormat("[RoR|Input] OIS stub: %s has no Android implementation "
                       "(D-006). Input arrives in Phase 5 via GameActivity.", what);
    }
}

const std::string s_stub_name = "TrusslineAndroidStub";

} // namespace

namespace OIS {

// --- InputManager ----------------------------------------------------------

InputManager* InputManager::createInputSystem(std::size_t)
{
    StubNotice("InputManager::createInputSystem(winHandle)");
    return nullptr;
}

InputManager* InputManager::createInputSystem(ParamList&)
{
    StubNotice("InputManager::createInputSystem(paramList)");
    return nullptr;
}

void InputManager::destroyInputSystem(InputManager*)
{
    StubNotice("InputManager::destroyInputSystem");
}

unsigned int InputManager::getVersionNumber()
{
    // OIS encodes version as (major << 16) | (minor << 8) | patch. Report the
    // version of the headers we compiled against, since that is what the code
    // was written for.
    return (1 << 16) | (5 << 8) | 1;
}

const std::string& InputManager::getVersionName()
{
    return s_stub_name;
}

const std::string& InputManager::inputSystemName()
{
    return s_stub_name;
}

int InputManager::getNumberOfDevices(Type)
{
    StubNotice("InputManager::getNumberOfDevices");
    return 0;
}

DeviceList InputManager::listFreeDevices()
{
    StubNotice("InputManager::listFreeDevices");
    return DeviceList();
}

Object* InputManager::createInputObject(Type, bool, const std::string&)
{
    // Returning nullptr rather than throwing: callers on the RoR side check for
    // null in some paths and would leak an OIS::Exception through code that has
    // no handler for it in others.
    StubNotice("InputManager::createInputObject");
    return nullptr;
}

void InputManager::destroyInputObject(Object*)
{
    StubNotice("InputManager::destroyInputObject");
}

// --- Effect (force feedback) -----------------------------------------------
//
// Force feedback is desktop wheel hardware. Phase 5 may map some of this onto
// the device vibrator, but that is a design question, not a port.

// Member order and names taken from OISEffect.h rather than guessed - note the
// handle is `_handle`, and `axes`/`effect` are declared last.
Effect::Effect(EForce ef, EType et) :
    force(ef), type(et), direction(OIS::Effect::North), trigger_button(-1),
    trigger_interval(0), replay_length(OIS_INFINITE), replay_delay(0),
    _handle(-1), effect(nullptr), axes(1)
{
    StubNotice("Effect::Effect");
}

Effect::~Effect() {}

ForceEffect* Effect::getForceEffect() const
{
    return effect;
}

void Effect::setNumAxes(short nAxes)
{
    axes = nAxes;
}

// --- JoyStick --------------------------------------------------------------

int JoyStick::getNumberOfComponents(ComponentType) const
{
    return 0;
}

// --- Exception -------------------------------------------------------------
//
// Needed only so the vtable and typeinfo exist; RoR catches OIS::Exception in
// its input setup path.

const char* Exception::what() const throw()
{
    return "OIS is not implemented on Android (Trussline stub, D-006)";
}

} // namespace OIS
