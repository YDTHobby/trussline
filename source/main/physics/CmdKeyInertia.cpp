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

#include "CmdKeyInertia.h"

#include <algorithm>
#include <cmath>

RoR::CmdKeyInertia::CmdKeyInertia()
    : m_last_output(0.f)
    , m_start_delay(0.f)
    , m_stop_delay(0.f)
    , m_time(0.f)
{}

float RoR::CmdKeyInertia::CalcCmdKeyDelay(float cmd_input, float dt)
{
    if (!m_start_curve || !m_stop_curve)
    {
        return cmd_input;
    }

    float calculated_output = m_last_output;
    float last_output = m_last_output;
    // rel difference to calculate if we have to use start values(accelerating) or stop values
    float rel_diff = std::fabs(cmd_input) - std::fabs(last_output);
    // difference to calculate if were are on the negative side
    float abs_diff = cmd_input - last_output;
    // if the value is close to our input, reset the timer
    if (std::fabs(abs_diff) < 0.002)
        m_time = 0;
    // +dt after the timer had been set to zero prevents the motion to stop at 0.002
    m_time += dt;

    const float start_factor = m_start_delay * m_time;
    const float stop_factor = m_stop_delay * m_time;
    // positive values between 0 and 1
    if (abs_diff > 0)
    { // we have to accelerate our last outout to the new commanded input
        if (rel_diff > 0)
            calculated_output = last_output + this->CalculateCmdOutput(start_factor, m_start_curve);
        if (rel_diff < 0)
        // we have to deccelerate our last outout to the new commanded input
            calculated_output = last_output + this->CalculateCmdOutput(stop_factor, m_stop_curve);
        if (calculated_output > cmd_input)
        // if the calculated value is bigger than input set to input to avoid overshooting
            calculated_output = cmd_input;
    }
    // negative values, mainly needed for hydros, between 0 and -1
    if (abs_diff < 0)
    {
        if (rel_diff > 0)
            calculated_output = last_output - this->CalculateCmdOutput(start_factor, m_start_curve);
        if (rel_diff < 0)
            calculated_output = last_output - this->CalculateCmdOutput(stop_factor, m_stop_curve);
        if (calculated_output < cmd_input)
            calculated_output = cmd_input;
    }
    m_last_output = calculated_output;
    return calculated_output;
}

float RoR::CmdKeyInertia::CalculateCmdOutput(float time, const InertiaCurve& curve)
{
    time = std::min(time, 1.0f);

    if (curve)
        return curve.Sample(time) * 0.001f;

    return 0;
}

void RoR::CmdKeyInertia::ResetCmdKeyDelay()
{
    // reset last_output and time, if we reset the truck
    m_last_output = 0.0;
    m_time = 0.0;
}

// -------------------------- Simple inertia --------------------------

float RoR::SimpleInertia::CalcSimpleDelay(bool input, float dt)
{
    if (input)
    {
        if (m_spline_time < 1.f)
        {
            m_spline_time += (dt / m_start_delay);
            if (m_spline_time > 1.f)
            {
                m_spline_time = 1.f;
            }
        }
    }
    else
    {
        if (m_spline_time > 0.f)
        {
            m_spline_time -= (dt / m_stop_delay);
            if (m_spline_time < 0.f)
            {
                m_spline_time = 0.f;
            }
        }
    }

    // If spline isn't set, just return 0.f/1.f (no inertia).
    if (input)
    {
        return m_start_curve ? m_start_curve.Sample(m_spline_time) : 1.f;
    }
    else
    {
        return m_stop_curve ? m_stop_curve.Sample(m_spline_time) : 0.f;
    }
}

