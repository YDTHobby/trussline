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

#include "CmdKeyInertiaConfig.h"

#include "Utils.h"

#include <OgreDataStream.h>
#include <OgreResourceGroupManager.h>
#include <OgreVector3.h>

namespace {

float SampleOgreSpline(void* context, float time)
{
    Ogre::SimpleSpline* spline = static_cast<Ogre::SimpleSpline*>(context);
    return spline->interpolate(time).y;
}

} // namespace

RoR::InertiaCurve RoR::CmdKeyInertiaConfig::GetCurveByName(const std::string& model)
{
    auto itor = m_splines.find(model);
    if (itor == m_splines.end())
        return InertiaCurve();

    InertiaCurve curve;
    curve.context = &itor->second;
    curve.sample = &SampleOgreSpline;
    return curve;
}

void RoR::CmdKeyInertiaConfig::LoadDefaultInertiaModels()
{
    try
    {
        Ogre::DataStreamPtr ds = Ogre::ResourceGroupManager::getSingleton().openResource("inertia_models.cfg", Ogre::RGN_AUTODETECT);
        std::string current_model;
        while (!ds->eof())
        {
            std::string line = SanitizeUtf8String(ds->getLine());
            Ogre::StringUtil::trim(line);

            if (line.empty() || line[0] == ';')
                continue;

            Ogre::StringVector args = Ogre::StringUtil::split(line, ",");
            if (args.size() == 1)
            {
                current_model = line;
            }
            else if (args.size() == 2 && !current_model.empty())
            {
                if (m_splines.find(current_model) == m_splines.end())
                    m_splines[current_model] = Ogre::SimpleSpline();

                const float point_x = Ogre::StringConverter::parseReal(args[0]);
                const float point_y = Ogre::StringConverter::parseReal(args[1]);
                m_splines[current_model].addPoint(Ogre::Vector3(point_x, point_y, 0.0f));
            }
        }
    }
    catch (std::exception& e)
    {
        RoR::LogFormat("[RoR|Inertia] Failed to load 'inertia_models.cfg', message: '%s'", e.what());
    }
}

int RoR::CmdKeyInertia::SetCmdKeyDelay(RoR::CmdKeyInertiaConfig& cfg, float start_delay, float stop_delay, std::string start_function, std::string stop_function)
{
    if (start_delay > 0)
        m_start_delay = start_delay;
    else
        RoR::LogFormat("[RoR|Inertia] Warning: Start Delay '%f', should be >0, using 0", start_delay);

    if (stop_delay > 0)
        m_stop_delay = stop_delay;
    else
        RoR::LogFormat("[RoR|Inertia] Warning: Stop Delay '%f', should be >0, using 0", start_delay);

    m_start_function = start_function;
    InertiaCurve start_curve = cfg.GetCurveByName(start_function);
    if (start_curve)
        m_start_curve = start_curve;
    else
        RoR::LogFormat("[RoR|Inertia] Start Function '%s' not found", start_function.c_str());

    m_stop_function = stop_function;
    InertiaCurve stop_curve = cfg.GetCurveByName(stop_function);
    if (stop_curve)
        m_stop_curve = stop_curve;
    else
        RoR::LogFormat("[RoR|Inertia] Stop Function '%s' not found", stop_function.c_str());

    return 0;
}

void RoR::SimpleInertia::SetSimpleDelay(RoR::CmdKeyInertiaConfig& cfg, float start_delay, float stop_delay, std::string start_function, std::string stop_function)
{
    if (start_delay > 0)
        m_start_delay = start_delay;
    else
        RoR::LogFormat("[RoR|SimpleInertia] Warning: Start Delay '%f', should be >0, using 0", start_delay);

    if (stop_delay > 0)
        m_stop_delay = stop_delay;
    else
        RoR::LogFormat("[RoR|SimpleInertia] Warning: Stop Delay '%f', should be >0, using 0", start_delay);

    InertiaCurve start_curve = cfg.GetCurveByName(start_function);
    if (start_curve)
        m_start_curve = start_curve;
    else
        RoR::LogFormat("[RoR|SimpleInertia] Start Function '%s' not found", start_function.c_str());

    InertiaCurve stop_curve = cfg.GetCurveByName(stop_function);
    if (stop_curve)
        m_stop_curve = stop_curve;
    else
        RoR::LogFormat("[RoR|SimpleInertia] Stop Function '%s' not found", stop_function.c_str());
}
