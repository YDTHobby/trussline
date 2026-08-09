/*
    This source file is part of Rigs of Rods
    Copyright 2005-2012 Pierre-Michel Ricordel
    Copyright 2007-2012 Thomas Fischer
    Copyright 2020-2023 Petr Ohlidal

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

#include <cstddef>
#include <string>

namespace RoR {

/// @addtogroup Gameplay
/// @{

class CmdKeyInertiaConfig;

/// Non-owning sampler used by the physics-side inertia state machines.
/// Resource/config implementations keep ownership of the referenced curve.
struct InertiaCurve
{
    typedef float (*SampleFn)(void* context, float time);

    void* context = nullptr;
    SampleFn sample = nullptr;

    explicit operator bool() const { return context != nullptr && sample != nullptr; }
    float Sample(float time) const { return sample(context, time); }
};

/// Designed to be run in physics loop (2khz)
class CmdKeyInertia
{
public:
    CmdKeyInertia();

    float CalcCmdKeyDelay(float cmd_input, float dt);
    int SetCmdKeyDelay(RoR::CmdKeyInertiaConfig& cfg, float start_delay, float stop_delay, std::string start_function, std::string stop_function);
    void ResetCmdKeyDelay();
    float GetStartDelay() const { return m_start_delay; }
    float GetStopDelay() const { return m_stop_delay; }
    const std::string& GetStartFunction() const { return m_start_function; }
    const std::string& GetStopFunction() const { return m_stop_function; }

protected:
    float               m_last_output;
    float               m_start_delay;
    float               m_stop_delay;
    float               m_time;
    std::string         m_start_function;
    InertiaCurve        m_start_curve;
    std::string         m_stop_function;
    InertiaCurve        m_stop_curve;

    float CalculateCmdOutput(float time, const InertiaCurve& curve);
};

/// Designed to be run on main/rendering loop (FPS)
class SimpleInertia
{
public:
    void SetSimpleDelay(RoR::CmdKeyInertiaConfig& cfg, float start_delay, float stop_delay, std::string start_function, std::string stop_function);

    /// Expected to be invoked in main/rendering loop, once per frame. The `dt` is in seconds.
    float CalcSimpleDelay(bool input, float dt);

protected:
    bool               m_last_input = false;
    float               m_start_delay = 0;
    float               m_stop_delay = 0;
    float               m_spline_time = 0;
    InertiaCurve       m_start_curve;
    InertiaCurve       m_stop_curve;
};

/// @} // addtogroup Gameplay

} // namespace RoR
