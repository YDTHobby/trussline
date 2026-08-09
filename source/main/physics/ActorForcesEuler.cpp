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

#include "AeroEngine.h"
#include "AirBrake.h"
#include "Airfoil.h"
#include "ApproxMath.h"
#include "Actor.h"
#include "Vec3Ogre.h"
#include "ActorAmbient.h"
#include "ActorManager.h"
#include "ActorNotify.h"
#include "Buoyance.h"
#include "CmdKeyInertia.h"
#include "Differentials.h"
#include "DynamicCollisions.h"
#include "PointColDetector.h"
#include "Engine.h"
#include "FlexAirfoil.h"
#include "Replay.h"
#include "ScrewProp.h"
#include "ScriptEvents.h"
#include "SlideNode.h" // complete type for Actor's m_slidenodes vector (ctor/dtor live here since V-71)
#include "TurboProp.h" // CalcAnimators reads turboprop torque/pitch state
#include "Str.h"
#include "SoundScriptManager.h"
#include "Wavefield.h"

#ifndef TL_SOLVER_STANDALONE
    // Complete pointee types for Actor's intrusive/unique handles: the
    // constructor and destructor emitted in this TU (V-71) instantiate their
    // cleanup paths. The standalone build gets stand-ins from
    // ForwardDeclarations.h instead.
#   include "AutoPilot.h"
#   include "CacheSystem.h"
#   include "DashBoardManager.h"
#   include "GfxActor.h"
#   include "TuneupFileFormat.h"
#   include "VehicleAI.h"
#endif

#include <cassert>
#include <limits>
#include <utility>

using namespace Ogre;
using namespace RoR;

// ---------------------------------------------------------------------------
// Math transcribed verbatim from OGRE 14.5.2 so both the application and the
// standalone solver run the *same* expressions (OgreMath.h, OgrePlane.h,
// OgreQuaternion.{h,cpp}, OgreVector.h). Do not "simplify"; the operation
// order is the contract.

static constexpr float SIM_PI = static_cast<float>(3.14159265358979323846);
static constexpr float SIM_HALF_PI = float(0.5 * SIM_PI);
static constexpr float SIM_RAD2DEG = float(180.0) / SIM_PI; // Math::fRad2Deg

// Plane(normal, ...) + Plane::projectVector(v). The plane's d term never
// participates in projectVector, so it is not carried.
struct SimProjectionPlane
{
    SimVec3 normal;
    explicit SimProjectionPlane(const SimVec3& n) : normal(n) {}

    SimVec3 projectVector(const SimVec3& v) const
    {
        // We know plane normal is unit length, so use simple method
        const float m00 = 1.0f - normal.x * normal.x, m01 = -normal.x * normal.y, m02 = -normal.x * normal.z;
        const float m10 = -normal.y * normal.x, m11 = 1.0f - normal.y * normal.y, m12 = -normal.y * normal.z;
        const float m20 = -normal.z * normal.x, m21 = -normal.z * normal.y, m22 = 1.0f - normal.z * normal.z;
        return SimVec3(m00 * v.x + m01 * v.y + m02 * v.z,
                       m10 * v.x + m11 * v.y + m12 * v.z,
                       m20 * v.x + m21 * v.y + m22 * v.z);
    }
};

// Vector3::getRotationTo(dest).w with no fallback axis: Sam Hocevar's
// "Quaternion from two vectors" as OGRE ships it, followed by
// Quaternion::normalise. Only W survives to the caller (CalcFuseDrag).
static float SimRotationToW(const SimVec3& from, const SimVec3& dest)
{
    const float a = std::sqrt(from.squaredLength() * dest.squaredLength());
    float b = a + dest.dotProduct(from);

    if (std::abs(2 * a - b) <= std::numeric_limits<float>::epsilon() || a == 0)
        return 1.0f; // Quaternion::IDENTITY

    SimVec3 axis;
    if (b < (float)1e-06 * a)
    {
        b = (float)0.0;
        axis = std::abs(from.x) > std::abs(from.z) ? SimVec3(-from.y, from.x, (float)0.0)
                                                   : SimVec3((float)0.0, -from.z, from.y);
    }
    else
    {
        axis = from.crossProduct(dest);
    }

    const float len = std::sqrt(b * b + axis.x * axis.x + axis.y * axis.y + axis.z * axis.z);
    return (1.0f / len) * b;
}

// Quaternion::operator*(Vector3): the nVidia SDK rotate, for an existing
// quaternion (getDirection's camera correction).
static SimVec3 SimQuatRotate(const SimQuat& q, const SimVec3& v)
{
    const SimVec3 qvec(q.x, q.y, q.z);
    SimVec3 uv = qvec.crossProduct(v);
    SimVec3 uuv = qvec.crossProduct(uv);
    uv *= (2.0f * q.w);
    uuv *= 2.0f;

    return v + uv + uuv;
}

// Quaternion(Radian(angle), unit_axis) * v: FromAngleAxis followed by the
// nVidia SDK rotate in Quaternion::operator*(Vector3).
static SimVec3 SimRotateAngleAxis(float angle, const SimVec3& axis, const SimVec3& v)
{
    const float half_angle = float(0.5 * angle);
    const float fsin = std::sin(half_angle);
    const float w = std::cos(half_angle);
    const SimVec3 qvec(fsin * axis.x, fsin * axis.y, fsin * axis.z);

    SimVec3 uv = qvec.crossProduct(v);
    SimVec3 uuv = qvec.crossProduct(uv);
    uv *= (2.0f * w);
    uuv *= 2.0f;

    return v + uv + uuv;
}
// ---------------------------------------------------------------------------

void Actor::CalcForcesEulerCompute(bool doUpdate, int num_steps)
{
    this->CalcNodes(); // must be done directly after the inter truck collisions are handled
    this->UpdateBoundingBoxes();
    this->CalcEventBoxes();
    this->CalcReplay();
    this->CalcAircraftForces(doUpdate);
    this->CalcFuseDrag();
    this->CalcBuoyance(doUpdate);
    this->CalcDifferentials();
    this->CalcWheels(doUpdate, num_steps);
    this->CalcShocks(doUpdate, num_steps);
    this->CalcHydros();
    this->CalcCommands(doUpdate);
    this->CalcTies();
    this->CalcTruckEngine(doUpdate); // must be done after the commands / engine triggers are updated
    this->CalcMouse();
    this->CalcBeams(doUpdate);
    this->CalcCabCollisions();
    this->updateSlideNodeForces(PHYSICS_DT); // must be done after the contacters are updated
    this->CalcForceFeedback(doUpdate);
}

void Actor::CalcForceFeedback(bool doUpdate)
{
    if (IsPlayerActor(this))
    {
        if (doUpdate)
        {
            m_force_sensors.Reset();
        }

        if (ar_current_cinecam != CINECAMERAID_INVALID)
        {
            m_force_sensors.accu_body_forces += ar_nodes[ar_camera_node_pos[ar_current_cinecam]].Forces;
        }

        for (hydrobeam_t& hydrobeam: ar_hydros)
        {
            beam_t* beam = &ar_beams[hydrobeam.hb_beam_index];
            if ((hydrobeam.hb_flags & (HYDRO_FLAG_DIR | HYDRO_FLAG_SPEED)) && !beam->bm_broken)
            {
                m_force_sensors.accu_hydros_forces += hydrobeam.hb_speed * beam->refL * beam->stress;
            }
        }
    }
}

void Actor::CalcMouse()
{
    if (m_mouse_grab_node != NODENUM_INVALID)
    {
        SimVec3 dir = m_mouse_grab_pos - ar_nodes[m_mouse_grab_node].AbsPosition;
        ar_nodes[m_mouse_grab_node].Forces += m_mouse_grab_move_force * dir;
    }
}

void Actor::CalcAircraftForces(bool doUpdate)
{
    //airbrake forces
    for (Airbrake* ab: ar_airbrakes)
        ab->applyForce();

    //turboprop forces
    for (int i = 0; i < ar_num_aeroengines; i++)
        if (ar_aeroengines[i])
            ar_aeroengines[i]->updateForces(PHYSICS_DT, doUpdate);

    //screwprop forces
    for (int i = 0; i < ar_num_screwprops; i++)
        if (ar_screwprops[i])
            ar_screwprops[i]->updateForces(doUpdate);

    //wing forces
    for (int i = 0; i < ar_num_wings; i++)
        if (ar_wings[i].fa)
            ar_wings[i].fa->updateForces();
}

void Actor::CalcFuseDrag()
{
    if (m_fusealge_airfoil && m_fusealge_width > 0.0f)
    {
        SimVec3 wind = -m_fusealge_front->Velocity;
        float wspeed = wind.length();
        SimVec3 axis = m_fusealge_front->RelPosition - m_fusealge_back->RelPosition;
        float s = axis.length() * m_fusealge_width;
        float cz, cx, cm;
        float v = SimRotationToW(axis, wind);
        float aoa = 0;
        if (v < 1.0 && v > -1.0)
            aoa = 2.0 * acos(v); //quaternion fun
        m_fusealge_airfoil->getparams(aoa, 1.0, 0.0, &cz, &cx, &cm);

        //tropospheric model valid up to 11.000m (33.000ft)
        float altitude = m_fusealge_front->AbsPosition.y;
        float sea_level_pressure = 101325; //in Pa
        float airpressure = sea_level_pressure * approx_pow(1.0 - 0.0065 * altitude / 288.1, 5.24947); //in Pa
        float airdensity = airpressure * 0.0000120896f;//1.225 at sea level

        //fuselage as an airfoil + parasitic drag (half fuselage front surface almost as a flat plane!)
        ar_fusedrag = ((cx * s + m_fusealge_width * m_fusealge_width * 0.5) * 0.5 * airdensity * wspeed / ar_num_nodes) * wind;
    }
}

const int BUOYANCY_SAMPLING_INTERVAL = 10; // steps (200x per sec)
const int BUOYANCY_VISUAL_UPDATE_INTERVAL = 40; // steps (50x per sec)

void Actor::CalcBuoyance(bool doUpdate)
{
    auto iwater = GetTerrainWater();
    if (!iwater || !ar_num_buoycabs)
    {
        return;
    }

    if (m_buoyance->buoy_total_steps % BUOYANCY_SAMPLING_INTERVAL == 0)
    {
        // ~~~ Create 2 snapshots of node forces: current and projected ~~~ //
        const float timeshift_sec = PHYSICS_DT * BUOYANCY_SAMPLING_INTERVAL;
        doUpdate = m_buoyance->buoy_total_steps % BUOYANCY_VISUAL_UPDATE_INTERVAL;
        if (doUpdate)
        {
            m_buoyance->buoy_debug_subcabs.clear();
        }

        for (size_t i = 0; i < m_buoyance->buoy_cached_nodes.size(); ++i)
        {
            // Refresh cached node from current simulation state
            NodeNum_t nodenum = m_buoyance->buoy_cached_nodes[i].nodenum;
            m_buoyance->buoy_cached_nodes[i].AbsPosition = ToVec3(ar_nodes[nodenum].AbsPosition);
            m_buoyance->buoy_cached_nodes[i].Velocity    = ToVec3(ar_nodes[nodenum].Velocity);
            m_buoyance->buoy_cached_nodes[i].Forces      = Vec3();

            // Projected node: advance position by N steps
            m_buoyance->buoy_projected_nodes[i].AbsPosition = ToVec3(ar_nodes[nodenum].AbsPosition + ar_nodes[nodenum].Velocity * timeshift_sec);
            m_buoyance->buoy_projected_nodes[i].Velocity = ToVec3(ar_nodes[nodenum].Velocity);
            m_buoyance->buoy_projected_nodes[i].Forces   = Vec3();
        }

        // Update node forces.
        for (int i = 0; i < ar_num_buoycabs; i++)
        {
            int tmpv = ar_buoycabs[i] * 3;

            BuoyCachedNode& bcn_a = m_buoyance->buoy_cached_nodes[ar_cabs_buoy_cache_ids[tmpv]];
            BuoyCachedNode& bcn_b = m_buoyance->buoy_cached_nodes[ar_cabs_buoy_cache_ids[tmpv+1]];
            BuoyCachedNode& bcn_c = m_buoyance->buoy_cached_nodes[ar_cabs_buoy_cache_ids[tmpv+2]];
            m_buoyance->update = doUpdate;
            m_buoyance->computeNodeForce(&bcn_a, &bcn_b, &bcn_c, ar_buoycab_types[i], /* timeshift: */ 0.f);

            BuoyCachedNode& bpn_a = m_buoyance->buoy_projected_nodes[ar_cabs_buoy_cache_ids[tmpv]];
            BuoyCachedNode& bpn_b = m_buoyance->buoy_projected_nodes[ar_cabs_buoy_cache_ids[tmpv+1]];
            BuoyCachedNode& bpn_c = m_buoyance->buoy_projected_nodes[ar_cabs_buoy_cache_ids[tmpv+2]];
            m_buoyance->update = false;
            m_buoyance->computeNodeForce(&bpn_a, &bpn_b, &bpn_c, ar_buoycab_types[i], timeshift_sec);
        }

        // Apply forces to nodes.
        for (const BuoyCachedNode& bcn: m_buoyance->buoy_cached_nodes)
        {
            ar_nodes[bcn.nodenum].Forces += ToOgreVector3(bcn.Forces);
        }

        m_buoyance->buoy_last_sample_steps = m_buoyance->buoy_total_steps;
    }
    else
    {
        // ~~~ Interpolate between cached_nodes and projected_nodes
        const float interp_ratio = static_cast<double>(m_buoyance->buoy_total_steps - m_buoyance->buoy_last_sample_steps) / BUOYANCY_SAMPLING_INTERVAL;

        // Apply forces to nodes.
        for (size_t i = 0; i < m_buoyance->buoy_cached_nodes.size(); ++i)
        {
            const NodeNum_t nodenum = m_buoyance->buoy_cached_nodes[i].nodenum;
            const Vec3& force_a = m_buoyance->buoy_cached_nodes[i].Forces;
            const Vec3& force_b = m_buoyance->buoy_projected_nodes[i].Forces;
            const Vec3 interp_force = force_a * (1.0f - interp_ratio) + force_b * interp_ratio;
            ar_nodes[nodenum].Forces += ToOgreVector3(interp_force);
        }
    }

    m_buoyance->buoy_total_steps++;
}

void Actor::CalcDifferentials()
{
    if (ar_engine && m_num_proped_wheels > 0)
    {
        float torque = ar_engine->getTorque() / m_num_proped_wheels;
        if (m_has_axles_section)
        {
            torque *= 2.0f; // Required to stay backwards compatible
        }
        for (int i = 0; i < ar_num_wheels; i++)
        {
            if (ar_wheels[i].wh_propulsed != WheelPropulsion::NONE && !ar_wheels[i].wh_is_detached)
            {
                ar_wheels[i].wh_torque += torque;
            }
        }
    }

    int num_axle_diffs = (m_transfer_case && m_transfer_case->tr_4wd_mode) ? m_num_axle_diffs + 1 : m_num_axle_diffs;

    // Handle detached wheels
    for (int i = 0; i < num_axle_diffs; i++)
    {
        int a_1 = m_axle_diffs[i]->di_idx_1;
        int a_2 = m_axle_diffs[i]->di_idx_2;
        wheel_t* axle_1_wheels[2] = {&ar_wheels[m_wheel_diffs[a_1]->di_idx_1], &ar_wheels[m_wheel_diffs[a_1]->di_idx_2]};
        wheel_t* axle_2_wheels[2] = {&ar_wheels[m_wheel_diffs[a_2]->di_idx_1], &ar_wheels[m_wheel_diffs[a_2]->di_idx_2]};
        if (axle_1_wheels[0]->wh_is_detached && axle_1_wheels[1]->wh_is_detached)
        {
            axle_1_wheels[0]->wh_speed = axle_2_wheels[0]->wh_speed;
            axle_1_wheels[1]->wh_speed = axle_2_wheels[1]->wh_speed;
        }
        if (axle_2_wheels[0]->wh_is_detached && axle_2_wheels[1]->wh_is_detached)
        {
            axle_2_wheels[0]->wh_speed = axle_1_wheels[0]->wh_speed;
            axle_2_wheels[1]->wh_speed = axle_1_wheels[1]->wh_speed;
        }
    }
    for (int i = 0; i < m_num_wheel_diffs; i++)
    {
        wheel_t* axle_wheels[2] = {&ar_wheels[m_wheel_diffs[i]->di_idx_1], &ar_wheels[m_wheel_diffs[i]->di_idx_2]};
        if (axle_wheels[0]->wh_is_detached) axle_wheels[0]->wh_speed = axle_wheels[1]->wh_speed;
        if (axle_wheels[1]->wh_is_detached) axle_wheels[1]->wh_speed = axle_wheels[0]->wh_speed;
    }

    // loop through all interaxle differentials, this is the torsion to keep
    // the axles aligned with each other as if they connected by a shaft
    for (int i = 0; i < num_axle_diffs; i++)
    {
        int a_1 = m_axle_diffs[i]->di_idx_1;
        int a_2 = m_axle_diffs[i]->di_idx_2;

        SimReal axle_torques[2] = {0.0f, 0.0f};
        DifferentialData diff_data =
        {
            {
                (ar_wheels[m_wheel_diffs[a_1]->di_idx_1].wh_speed + ar_wheels[m_wheel_diffs[a_1]->di_idx_2].wh_speed) * 0.5f,
                (ar_wheels[m_wheel_diffs[a_2]->di_idx_1].wh_speed + ar_wheels[m_wheel_diffs[a_2]->di_idx_2].wh_speed) * 0.5f
            },
            m_axle_diffs[i]->di_delta_rotation,
            {axle_torques[0], axle_torques[1]},
            ar_wheels[m_wheel_diffs[a_1]->di_idx_1].wh_torque + ar_wheels[m_wheel_diffs[a_1]->di_idx_2].wh_torque +
            ar_wheels[m_wheel_diffs[a_2]->di_idx_1].wh_torque + ar_wheels[m_wheel_diffs[a_2]->di_idx_2].wh_torque,
            PHYSICS_DT
        };

        m_axle_diffs[i]->CalcAxleTorque(diff_data);

        m_axle_diffs[i]->di_delta_rotation = diff_data.delta_rotation;

        ar_wheels[m_wheel_diffs[a_1]->di_idx_1].wh_torque = diff_data.out_torque[0] * 0.5f;
        ar_wheels[m_wheel_diffs[a_1]->di_idx_2].wh_torque = diff_data.out_torque[0] * 0.5f;
        ar_wheels[m_wheel_diffs[a_2]->di_idx_1].wh_torque = diff_data.out_torque[1] * 0.5f;
        ar_wheels[m_wheel_diffs[a_2]->di_idx_2].wh_torque = diff_data.out_torque[1] * 0.5f;
    }

    // loop through all interwheel differentials, this is the torsion to keep
    // the wheels aligned with each other as if they connected by a shaft
    for (int i = 0; i < m_num_wheel_diffs; i++)
    {
        SimReal axle_torques[2] = {0.0f, 0.0f};
        wheel_t* axle_wheels[2] = {&ar_wheels[m_wheel_diffs[i]->di_idx_1], &ar_wheels[m_wheel_diffs[i]->di_idx_2]};

        DifferentialData diff_data =
        {
            {axle_wheels[0]->wh_speed, axle_wheels[1]->wh_speed},
            m_wheel_diffs[i]->di_delta_rotation,
            {axle_torques[0], axle_torques[1]},
            axle_wheels[0]->wh_torque + axle_wheels[1]->wh_torque,
            PHYSICS_DT
        };

        m_wheel_diffs[i]->CalcAxleTorque(diff_data);

        m_wheel_diffs[i]->di_delta_rotation = diff_data.delta_rotation;

        ar_wheels[m_wheel_diffs[i]->di_idx_1].wh_torque = diff_data.out_torque[0];
        ar_wheels[m_wheel_diffs[i]->di_idx_2].wh_torque = diff_data.out_torque[1];
    }
}

void Actor::CalcWheels(bool doUpdate, int num_steps)
{
    // driving aids traction control & anti-lock brake pulse
    tc_timer += PHYSICS_DT;
    alb_timer += PHYSICS_DT;

    if (alb_timer >= alb_pulse_time)
    {
        alb_timer = 0.0f;
        alb_pulse_state = !alb_pulse_state;
    }
    if (tc_timer >= tc_pulse_time)
    {
        tc_timer = 0.0f;
        tc_pulse_state = !tc_pulse_state;
    }

    m_antilockbrake = false;
    m_tractioncontrol = false;

    ar_wheel_spin = 0.0f;
    ar_wheel_speed = 0.0f;

    for (int i = 0; i < ar_num_wheels; i++)
    {
        if (doUpdate)
        {
            ar_wheels[i].debug_rpm = 0.0f;
            ar_wheels[i].debug_torque = 0.0f;
            ar_wheels[i].debug_vel = SimVec3(0.0f, 0.0f, 0.0f);
            ar_wheels[i].debug_slip = SimVec3(0.0f, 0.0f, 0.0f);
            ar_wheels[i].debug_force = SimVec3(0.0f, 0.0f, 0.0f);
            ar_wheels[i].debug_scaled_cforce = SimVec3(0.0f, 0.0f, 0.0f);
        }

        if (ar_wheels[i].wh_is_detached)
            continue;

        float relspeed = ar_nodes[0].Velocity.dotProduct(getDirection());
        float curspeed = fabs(relspeed);
        float wheel_slip = fabs(ar_wheels[i].wh_speed - relspeed) / std::max(1.0f, curspeed);

        // traction control
        if (tc_mode && fabs(ar_wheels[i].wh_torque) > 0.0f && fabs(ar_wheels[i].wh_speed) > curspeed && wheel_slip > tc_wheelslip_constant)
        {
            if (tc_pulse_state)
            {
                ar_wheels[i].wh_tc_coef = curspeed / fabs(ar_wheels[i].wh_speed);
                ar_wheels[i].wh_tc_coef = pow(ar_wheels[i].wh_tc_coef, tc_ratio);
            }
            float tc_coef = pow(ar_wheels[i].wh_tc_coef, std::min(std::abs(ar_wheels[i].wh_speed) / 5.0f, 1.0f));
            ar_wheels[i].wh_torque *= tc_coef;
            m_tractioncontrol = true;
        }
        else
        {
            ar_wheels[i].wh_tc_coef = 1.0f;
        }

        if (ar_wheels[i].wh_braking != WheelBraking::NONE)
        {
            // footbrake
            float abrake = ar_brake_force * ar_brake;

            // handbrake
            float hbrake = 0.0f;
            if (ar_parking_brake && (ar_wheels[i].wh_braking != WheelBraking::FOOT_ONLY))
            {
                hbrake = m_handbrake_force;
            }

            // directional braking
            float dbrake = 0.0f;
            if ((ar_wheels[i].wh_speed < 20.0f)
                && (((ar_wheels[i].wh_braking == WheelBraking::FOOT_HAND_SKID_LEFT)  && (ar_hydro_dir_state > 0.0f))
                 || ((ar_wheels[i].wh_braking == WheelBraking::FOOT_HAND_SKID_RIGHT) && (ar_hydro_dir_state < 0.0f))))
            {
                dbrake = ar_brake_force * abs(ar_hydro_dir_state);
            }

            if (abrake != 0.0 || dbrake != 0.0 || hbrake != 0.0)
            {
                float adbrake = abrake + dbrake;

                // anti-lock braking
                if (alb_mode && curspeed > alb_minspeed && curspeed > fabs(ar_wheels[i].wh_speed) && (adbrake > 0.0f) && wheel_slip > 0.25f)
                {
                    if (alb_pulse_state)
                    {
                        ar_wheels[i].wh_alb_coef = fabs(ar_wheels[i].wh_speed) / curspeed;
                        ar_wheels[i].wh_alb_coef = pow(ar_wheels[i].wh_alb_coef, alb_ratio);
                    }
                    adbrake *= ar_wheels[i].wh_alb_coef;
                    m_antilockbrake = true;
                }

                float force = -ar_wheels[i].wh_avg_speed * ar_wheels[i].wh_radius * ar_wheels[i].wh_mass / PHYSICS_DT;
                force -= ar_wheels[i].wh_last_retorque;

                if (ar_wheels[i].wh_speed > 0)
                    ar_wheels[i].wh_torque += std::max(std::min(force, 0.0f), -(adbrake + hbrake)); // Math::Clamp's audited max(min()) order
                else
                    ar_wheels[i].wh_torque += std::max(std::min(force, +(adbrake + hbrake)), 0.0f);
            }
            else
            {
                ar_wheels[i].wh_alb_coef = 1.0f;
            }
        }

        ar_wheels[i].debug_torque += ar_wheels[i].wh_torque / (float)num_steps;

        // application to wheel
        SimVec3 axis = (ar_wheels[i].wh_axis_node_1->RelPosition - ar_wheels[i].wh_axis_node_0->RelPosition).normalisedCopy();
        float axis_precalc = ar_wheels[i].wh_torque / (SimReal)(ar_wheels[i].wh_num_nodes);

        float expected_wheel_speed = ar_wheels[i].wh_speed;
        ar_wheels[i].wh_speed = 0.0f;

        SimReal contact_counter = 0.0f;
        SimVec3 slip = SimVec3(0.0f, 0.0f, 0.0f);
        SimVec3 force = SimVec3(0.0f, 0.0f, 0.0f);
        for (int j = 0; j < ar_wheels[i].wh_num_nodes; j++)
        {
            node_t* outer_node = ar_wheels[i].wh_nodes[j];
            node_t* inner_node = (j % 2) ? ar_wheels[i].wh_axis_node_1 : ar_wheels[i].wh_axis_node_0;

            SimVec3 radius = outer_node->RelPosition - inner_node->RelPosition;
            float inverted_rlen = 1.0f / radius.length();

            if (ar_wheels[i].wh_propulsed == WheelPropulsion::BACKWARD)
            {
                radius = -radius;
            }

            SimVec3 dir = axis.crossProduct(radius) * inverted_rlen;
            ar_wheels[i].wh_nodes[j]->Forces += dir * axis_precalc * inverted_rlen;
            ar_wheels[i].wh_speed += (outer_node->Velocity - inner_node->Velocity).dotProduct(dir);

            if (ar_wheels[i].wh_nodes[j]->nd_has_ground_contact || ar_wheels[i].wh_nodes[j]->nd_has_mesh_contact)
            {
                contact_counter += 1.0f;
                float force_ratio = ar_wheels[i].wh_nodes[j]->nd_last_collision_force.length();
                slip  += ar_wheels[i].wh_nodes[j]->nd_last_collision_slip * force_ratio;
                force += ar_wheels[i].wh_nodes[j]->nd_last_collision_force;
            }
        }
        if (contact_counter > 0.0f && !force.isZeroLength())
        {
            slip /= force.length(); // slip vector weighted by down force
            slip /= contact_counter; // average slip vector
            force /= contact_counter; // average force vector
            SimVec3 normal = force.normalisedCopy(); // contact plane normal
            SimVec3 v = ar_wheels[i].wh_axis_node_0->Velocity.midPoint(ar_wheels[i].wh_axis_node_1->Velocity);
            SimVec3 vel = v - v.dotProduct(normal) * normal;
            ar_wheels[i].debug_vel   += vel / (float)num_steps;
            ar_wheels[i].debug_slip  += slip / (float)num_steps;
            ar_wheels[i].debug_force += force / (float)num_steps;
        }

        ar_wheels[i].wh_speed /= (SimReal)ar_wheels[i].wh_num_nodes;
        ar_wheels[i].wh_net_rp += (ar_wheels[i].wh_speed / ar_wheels[i].wh_radius) * PHYSICS_DT;
        // We overestimate the average speed on purpose in order to improve the quality of the braking force estimate
        ar_wheels[i].wh_avg_speed = ar_wheels[i].wh_avg_speed * 0.99 + ar_wheels[i].wh_speed * 0.1;
        ar_wheels[i].debug_rpm += RAD_PER_SEC_TO_RPM * ar_wheels[i].wh_speed / ar_wheels[i].wh_radius / (float)num_steps;
        if (ar_wheels[i].wh_propulsed == WheelPropulsion::FORWARD)
        {
            float speedacc = ar_wheels[i].wh_speed / (float)m_num_proped_wheels;
            ar_wheel_speed += speedacc;                          // Accumulate the average wheel speed (m/s)
            ar_wheel_spin  += speedacc / ar_wheels[i].wh_radius; // Accumulate the average wheel spin  (radians)
        }

        expected_wheel_speed += ((ar_wheels[i].wh_last_torque / ar_wheels[i].wh_radius) / ar_wheels[i].wh_mass) * PHYSICS_DT;
        ar_wheels[i].wh_last_retorque = ar_wheels[i].wh_mass * (ar_wheels[i].wh_speed - expected_wheel_speed) / PHYSICS_DT;

        // reaction torque
        SimVec3 rradius = ar_wheels[i].wh_arm_node->RelPosition - ar_wheels[i].wh_near_attach_node->RelPosition;
        SimVec3 radius = SimProjectionPlane(axis).projectVector(rradius);
        float offset = (rradius - radius).length(); // length of the error arm
        SimReal rlen = radius.normalise(); // length of the projected arm
        // TODO: Investigate the offset length abort condition ~ ulteq 10/2018
        if (rlen > 0.01 && offset * 2.0f < rlen && fabs(ar_wheels[i].wh_torque) > 0.01f)
        {
            SimVec3 cforce = axis.crossProduct(radius);
            // modulate the force according to induced torque error
            cforce *= (0.5f * ar_wheels[i].wh_torque / rlen) * (1.0f - ((offset * 2.0f) / rlen)); // linear modulation
            ar_wheels[i].wh_arm_node->Forces -= cforce;
            ar_wheels[i].wh_near_attach_node->Forces += cforce;
            ar_wheels[i].debug_scaled_cforce += cforce / ar_total_mass / (float)num_steps;
        }

        ar_wheels[i].wh_last_torque = ar_wheels[i].wh_torque;
        ar_wheels[i].wh_torque = 0.0f;
    }

    ar_avg_wheel_speed = ar_avg_wheel_speed * 0.995 + ar_wheel_speed * 0.005;

    if (ar_engine)
    {
        ar_engine->setWheelSpin(ar_wheel_spin * RAD_PER_SEC_TO_RPM); // Update the driveshaft speed
    }

    if (doUpdate)
    {
        if (!m_antilockbrake)
        {
            SOUND_STOP(ar_instance_id, SS_TRIG_ALB_ACTIVE);
        }
        else
        {
            SOUND_START(ar_instance_id, SS_TRIG_ALB_ACTIVE);
        }

        if (!m_tractioncontrol)
        {
            SOUND_STOP(ar_instance_id, SS_TRIG_TC_ACTIVE);
        }
        else
        {
            SOUND_START(ar_instance_id, SS_TRIG_TC_ACTIVE);
        }
    }

    // calculate driven distance
    float distance_driven = fabs(ar_wheel_speed * PHYSICS_DT);
    m_odometer_total += distance_driven;
    m_odometer_user += distance_driven;
}

void Actor::CalcShocks(bool doUpdate, int num_steps)
{
    //variable shocks for stabilization
    if (this->ar_has_active_shocks && m_stabilizer_shock_request)
    {
        if ((m_stabilizer_shock_request == 1 && m_stabilizer_shock_ratio < 0.1) || (m_stabilizer_shock_request == -1 && m_stabilizer_shock_ratio > -0.1))
            m_stabilizer_shock_ratio = m_stabilizer_shock_ratio + (float)m_stabilizer_shock_request * PHYSICS_DT * STAB_RATE;
        for (int i = 0; i < ar_num_shocks; i++)
        {
            // active shocks now
            if (ar_shocks[i].flags & SHOCK_FLAG_RACTIVE)
                ar_beams[ar_shocks[i].beamid].L = ar_beams[ar_shocks[i].beamid].refL * (1.0 + m_stabilizer_shock_ratio);
            else if (ar_shocks[i].flags & SHOCK_FLAG_LACTIVE)
                ar_beams[ar_shocks[i].beamid].L = ar_beams[ar_shocks[i].beamid].refL * (1.0 - m_stabilizer_shock_ratio);
        }
    }
    //auto shock adjust
    if (this->ar_has_active_shocks && doUpdate)
    {
        m_stabilizer_shock_sleep -= PHYSICS_DT * num_steps;

        float roll = asin(GetCameraRoll().dotProduct(SimVec3(0.0f, 1.0f, 0.0f)));
        //mWindow->setDebugText("Roll:"+ std::to_string(roll));
        if (fabs(roll) > 0.2)
        {
            m_stabilizer_shock_sleep = -1.0; //emergency timeout stop
        }
        if (fabs(roll) > 0.01 && m_stabilizer_shock_sleep < 0.0)
        {
            if (roll > 0.0 && m_stabilizer_shock_request != -1)
            {
                m_stabilizer_shock_request = 1;
            }
            else if (roll < 0.0 && m_stabilizer_shock_request != 1)
            {
                m_stabilizer_shock_request = -1;
            }
            else
            {
                m_stabilizer_shock_request = 0;
                m_stabilizer_shock_sleep = 3.0;
            }
        }
        else
        {
            m_stabilizer_shock_request = 0;
        }

        if (m_stabilizer_shock_request && fabs(m_stabilizer_shock_ratio) < 0.1)
            SOUND_START(ar_instance_id, SS_TRIG_AIR);
        else
            SOUND_STOP(ar_instance_id, SS_TRIG_AIR);
    }
}

void Actor::CalcHydros()
{
    //direction
    if (ar_hydro_dir_state != 0 || ar_hydro_dir_command != 0)
    {
        if (!ar_hydro_speed_coupling_active)
        {
            // need a maximum rate for analog devices, otherwise hydro beams break
            float smoothing   = std::max(std::min(GetAnalogInputSmoothing(),   2.0f), 0.5f); // Math::Clamp's audited max(min()) order
            float sensitivity = std::max(std::min(GetAnalogInputSensitivity(), 2.0f), 0.5f);
            float diff = ar_hydro_dir_command - ar_hydro_dir_state;
            float rate = std::exp(-std::min(std::abs(diff), 1.0f) / sensitivity) * diff;
            ar_hydro_dir_state += (10.0f / smoothing) * PHYSICS_DT * rate;
        }
        else
        {
            if (ar_hydro_dir_command != 0)
            {
                if (!ar_hydro_speed_coupling_enabled)
                {
                    float rate = std::max(1.2f, 30.0f / (10.0f));
                    if (ar_hydro_dir_state > ar_hydro_dir_command)
                        ar_hydro_dir_state -= PHYSICS_DT * rate;
                    else
                        ar_hydro_dir_state += PHYSICS_DT * rate;
                }
                else
                {
                    // minimum rate: 20% --> enables to steer high velocity vehicles
                    float rate = std::max(1.2f, 30.0f / (10.0f + std::abs(ar_wheel_speed / 2.0f)));
                    if (ar_hydro_dir_state > ar_hydro_dir_command)
                        ar_hydro_dir_state -= PHYSICS_DT * rate;
                    else
                        ar_hydro_dir_state += PHYSICS_DT * rate;
                }
            }
            float dirdelta = PHYSICS_DT;
            if (ar_hydro_dir_state > dirdelta)
                ar_hydro_dir_state -= dirdelta;
            else if (ar_hydro_dir_state < -dirdelta)
                ar_hydro_dir_state += dirdelta;
            else
                ar_hydro_dir_state = 0;
        }
    }
    //aileron
    if (ar_hydro_aileron_state != 0 || ar_hydro_aileron_command != 0)
    {
        if (ar_hydro_aileron_command != 0)
        {
            if (ar_hydro_aileron_state > ar_hydro_aileron_command)
                ar_hydro_aileron_state -= PHYSICS_DT * 4.0;
            else
                ar_hydro_aileron_state += PHYSICS_DT * 4.0;
        }
        float delta = PHYSICS_DT;
        if (ar_hydro_aileron_state > delta)
            ar_hydro_aileron_state -= delta;
        else if (ar_hydro_aileron_state < -delta)
            ar_hydro_aileron_state += delta;
        else
            ar_hydro_aileron_state = 0;
    }
    //rudder
    if (ar_hydro_rudder_state != 0 || ar_hydro_rudder_command != 0)
    {
        if (ar_hydro_rudder_command != 0)
        {
            if (ar_hydro_rudder_state > ar_hydro_rudder_command)
                ar_hydro_rudder_state -= PHYSICS_DT * 4.0;
            else
                ar_hydro_rudder_state += PHYSICS_DT * 4.0;
        }

        float delta = PHYSICS_DT;
        if (ar_hydro_rudder_state > delta)
            ar_hydro_rudder_state -= delta;
        else if (ar_hydro_rudder_state < -delta)
            ar_hydro_rudder_state += delta;
        else
            ar_hydro_rudder_state = 0;
    }
    //elevator
    if (ar_hydro_elevator_state != 0 || ar_hydro_elevator_command != 0)
    {
        if (ar_hydro_elevator_command != 0)
        {
            if (ar_hydro_elevator_state > ar_hydro_elevator_command)
                ar_hydro_elevator_state -= PHYSICS_DT * 4.0;
            else
                ar_hydro_elevator_state += PHYSICS_DT * 4.0;
        }
        float delta = PHYSICS_DT;
        if (ar_hydro_elevator_state > delta)
            ar_hydro_elevator_state -= delta;
        else if (ar_hydro_elevator_state < -delta)
            ar_hydro_elevator_state += delta;
        else
            ar_hydro_elevator_state = 0;
    }
    //update length, dirstate between -1.0 and 1.0
    const int num_hydros = static_cast<int>(ar_hydros.size());
    for (int i = 0; i < num_hydros; ++i)
    {
        hydrobeam_t& hydrobeam = ar_hydros[i];

        //compound hydro
        float cstate = 0.0f;
        int div = 0;
        if (hydrobeam.hb_flags & HYDRO_FLAG_SPEED)
        {
            //special treatment for SPEED
            if (ar_wheel_speed < 12.0f)
                cstate += ar_hydro_dir_state * (12.0f - ar_wheel_speed) / 12.0f;
            div++;
        }
        if (hydrobeam.hb_flags & HYDRO_FLAG_DIR)
        {
            cstate += ar_hydro_dir_state;
            div++;
        }
        if (hydrobeam.hb_flags & HYDRO_FLAG_AILERON)
        {
            cstate += ar_hydro_aileron_state;
            div++;
        }
        if (hydrobeam.hb_flags & HYDRO_FLAG_RUDDER)
        {
            cstate += ar_hydro_rudder_state;
            div++;
        }
        if (hydrobeam.hb_flags & HYDRO_FLAG_ELEVATOR)
        {
            cstate += ar_hydro_elevator_state;
            div++;
        }
        if (hydrobeam.hb_flags & HYDRO_FLAG_REV_AILERON)
        {
            cstate -= ar_hydro_aileron_state;
            div++;
        }
        if (hydrobeam.hb_flags & HYDRO_FLAG_REV_RUDDER)
        {
            cstate -= ar_hydro_rudder_state;
            div++;
        }
        if (hydrobeam.hb_flags & HYDRO_FLAG_REV_ELEVATOR)
        {
            cstate -= ar_hydro_elevator_state;
            div++;
        }

        const uint16_t beam_idx = hydrobeam.hb_beam_index;

        if (cstate > 1.0)
            cstate = 1.0;
        if (cstate < -1.0)
            cstate = -1.0;

        // Animators
        if (hydrobeam.hb_anim_flags)
        {
            this->CalcAnimators(hydrobeam, cstate, div);
        }

        // Final composition
        if (div)
        {
            cstate /= (float)div;

            cstate = hydrobeam.hb_inertia.CalcCmdKeyDelay(cstate, PHYSICS_DT);

            if (!(hydrobeam.hb_flags & HYDRO_FLAG_SPEED) && !hydrobeam.hb_anim_flags)
                ar_hydro_dir_wheel_display = cstate;

            float factor = 1.0 - cstate * hydrobeam.hb_speed;

            // check and apply animators limits if set
            if (hydrobeam.hb_anim_flags)
            {
                if (factor < 1.0f - ar_beams[beam_idx].shortbound)
                    factor = 1.0f - ar_beams[beam_idx].shortbound;
                if (factor > 1.0f + ar_beams[beam_idx].longbound)
                    factor = 1.0f + ar_beams[beam_idx].longbound;
            }

            ar_beams[beam_idx].L = hydrobeam.hb_ref_length * factor;
        }
    }
}

void Actor::CalcCommands(bool doUpdate)
{
    if (m_has_command_beams)
    {
        int active = 0;
        bool requested = false;
        float work = 0.0;

        // hydraulics ready?
        if (ar_engine)
            ar_engine_hydraulics_ready = ar_engine->getRPM() > ar_engine->getIdleRPM() * 0.95f;
        else
            ar_engine_hydraulics_ready = true;

        // crankfactor
        float crankfactor = 1.0f;
        if (ar_engine)
            crankfactor = ar_engine->getCrankFactor();

        // speed up machines
        if (ar_driveable == MACHINE)
            crankfactor = 2;

        for (int i = 1; i <= MAX_COMMANDS; i++) // BEWARE: commandkeys are indexed 1-MAX_COMMANDS!
        {
            for (int j = 0; j < (int)ar_command_key[i].beams.size(); j++)
            {
                ar_command_key[i].beams[j].cmb_state->auto_move_lock = false;
            }
        }

        for (int i = 1; i <= MAX_COMMANDS; i++) // BEWARE: commandkeys are indexed 1-MAX_COMMANDS!
        {
            float oldValue = ar_command_key[i].commandValue;

            ar_command_key[i].commandValue = std::max(ar_command_key[i].playerInputValue, ar_command_key[i].triggerInputValue);

            ar_command_key[i].triggerInputValue = 0.0f;

            if (ar_command_key[i].commandValue > 0.01f && oldValue < 0.01f)
            {
                // just started
                ar_command_key[i].commandValueState = 1;
            }
            else if (ar_command_key[i].commandValue < 0.01f && oldValue > 0.01f)
            {
                // just stopped
                ar_command_key[i].commandValueState = -1;
            }

            for (int j = 0; j < (int)ar_command_key[i].beams.size(); j++)
            {
                if (ar_command_key[i].commandValue >= 0.5)
                {
                    ar_command_key[i].beams[j].cmb_state->auto_move_lock = true;
                    if (ar_command_key[i].beams[j].cmb_is_autocentering)
                    {
                        ar_command_key[i].beams[j].cmb_state->auto_moving_mode = 0;
                    }
                }
            }
        }

        // now process normal commands
        for (int i = 1; i <= MAX_COMMANDS; i++) // BEWARE: commandkeys are indexed 1-MAX_COMMANDS!
        {
            bool requestpower = false;
            for (int j = 0; j < (int)ar_command_key[i].beams.size(); j++)
            {
                commandbeam_t& cmd_beam = ar_command_key[i].beams[j];
                int bbeam_dir = (cmd_beam.cmb_is_contraction) ? -1 : 1;
                int bbeam = cmd_beam.cmb_beam_index;

                if (bbeam > ar_num_beams)
                    continue;

                // restrict forces
                if (cmd_beam.cmb_is_force_restricted)
                    crankfactor = std::min(crankfactor, 1.0f);

                float v = ar_command_key[i].commandValue;
                int& vst = ar_command_key[i].commandValueState;

                // self centering
                if (cmd_beam.cmb_is_autocentering && !cmd_beam.cmb_state->auto_move_lock)
                {
                    // check for some error
                    if (ar_beams[bbeam].refL == 0 || ar_beams[bbeam].L == 0)
                        continue;

                    float current = (ar_beams[bbeam].L / ar_beams[bbeam].refL);

                    if (fabs(current - cmd_beam.cmb_center_length) < 0.0001)
                    {
                        // hold condition
                        cmd_beam.cmb_state->auto_moving_mode = 0;
                    }
                    else
                    {
                        int mode = cmd_beam.cmb_state->auto_moving_mode;

                        // determine direction
                        if (current > cmd_beam.cmb_center_length)
                            cmd_beam.cmb_state->auto_moving_mode = -1;
                        else
                            cmd_beam.cmb_state->auto_moving_mode = 1;

                        // avoid overshooting
                        if (mode != 0 && mode != cmd_beam.cmb_state->auto_moving_mode)
                        {
                            ar_beams[bbeam].L = cmd_beam.cmb_center_length * ar_beams[bbeam].refL;
                            cmd_beam.cmb_state->auto_moving_mode = 0;
                        }
                    }
                }

                if (ar_beams[bbeam].refL != 0 && ar_beams[bbeam].L != 0)
                {
                    float clen = ar_beams[bbeam].L / ar_beams[bbeam].refL;
                    if ((bbeam_dir > 0 && clen < cmd_beam.cmb_boundary_length) || (bbeam_dir < 0 && clen > cmd_beam.cmb_boundary_length))
                    {
                        float dl = ar_beams[bbeam].L;

                        if (cmd_beam.cmb_is_1press_center)
                        {
                            // one press + centering
                            if (bbeam_dir * cmd_beam.cmb_state->auto_moving_mode > 0 && bbeam_dir * clen > bbeam_dir * cmd_beam.cmb_center_length && !cmd_beam.cmb_state->pressed_center_mode)
                            {
                                cmd_beam.cmb_state->pressed_center_mode = true;
                                cmd_beam.cmb_state->auto_moving_mode = 0;
                            }
                            else if (bbeam_dir * cmd_beam.cmb_state->auto_moving_mode < 0 && bbeam_dir * clen > bbeam_dir * cmd_beam.cmb_center_length && cmd_beam.cmb_state->pressed_center_mode)
                            {
                                cmd_beam.cmb_state->pressed_center_mode = false;
                            }
                        }
                        if (cmd_beam.cmb_is_1press || cmd_beam.cmb_is_1press_center)
                        {
                            bool key = (v > 0.5);
                            if (bbeam_dir * cmd_beam.cmb_state->auto_moving_mode <= 0 && key)
                            {
                                cmd_beam.cmb_state->auto_moving_mode = bbeam_dir * 1;
                            }
                            else if (cmd_beam.cmb_state->auto_moving_mode == bbeam_dir * 1 && !key)
                            {
                                cmd_beam.cmb_state->auto_moving_mode = bbeam_dir * 2;
                            }
                            else if (cmd_beam.cmb_state->auto_moving_mode == bbeam_dir * 2 && key)
                            {
                                cmd_beam.cmb_state->auto_moving_mode = bbeam_dir * 3;
                            }
                            else if (cmd_beam.cmb_state->auto_moving_mode == bbeam_dir * 3 && !key)
                            {
                                cmd_beam.cmb_state->auto_moving_mode = 0;
                            }
                        }

                        v = ar_command_key[i].command_inertia.CalcCmdKeyDelay(v, PHYSICS_DT);

                        if (bbeam_dir * cmd_beam.cmb_state->auto_moving_mode > 0)
                            v = 1;

                        if (cmd_beam.cmb_needs_engine && ((ar_engine && !ar_engine->isRunning()) || !ar_engine_hydraulics_ready))
                            continue;

                        if (v > 0.0f && cmd_beam.cmb_engine_coupling > 0.0f)
                            requestpower = true;

#ifdef USE_OPENAL
                        if (cmd_beam.cmb_plays_sound)
                        {
                            // command sounds
                            if (vst == 1)
                            {
                                // just started
                                SOUND_STOP_LINKED(ar_instance_id, SS_TRIG_LINKED_COMMAND, SL_COMMAND, -i);
                                SOUND_START_LINKED(ar_instance_id, SS_TRIG_LINKED_COMMAND, SL_COMMAND, i);
                                vst = 0;
                            }
                            else if (vst == -1)
                            {
                                // just stopped
                                SOUND_STOP_LINKED(ar_instance_id, SS_TRIG_LINKED_COMMAND, SL_COMMAND, i);
                                vst = 0;
                            }
                            else if (vst == 0)
                            {
                                // already running, modulate
                                SOUND_MODULATE_LINKED(ar_instance_id, SS_MOD_LINKED_COMMANDRATE, v, SL_COMMAND, i);
                            }
                        }
#endif //USE_OPENAL
                        float cf = 1.0f;

                        if (cmd_beam.cmb_engine_coupling > 0)
                            cf = crankfactor;

                        if (bbeam_dir > 0)
                            ar_beams[bbeam].L *= (1.0 + cmd_beam.cmb_speed * v * cf * PHYSICS_DT / ar_beams[bbeam].L);
                        else
                            ar_beams[bbeam].L *= (1.0 - cmd_beam.cmb_speed * v * cf * PHYSICS_DT / ar_beams[bbeam].L);

                        dl = fabs(dl - ar_beams[bbeam].L);
                        if (requestpower)
                        {
                            active++;
                            work += fabs(ar_beams[bbeam].stress) * dl * cmd_beam.cmb_engine_coupling;
                        }
                    }
                    else if ((cmd_beam.cmb_is_1press || cmd_beam.cmb_is_1press_center) && bbeam_dir * cmd_beam.cmb_state->auto_moving_mode > 0)
                    {
                        // beyond length
                        cmd_beam.cmb_state->auto_moving_mode = 0;
                    }
                }
            }
            // also for rotators
            for (int j = 0; j < (int)ar_command_key[i].rotators.size(); j++)
            {
                float v = 0.0f;
                int rota = std::abs(ar_command_key[i].rotators[j]) - 1;

                if (ar_rotators[rota].needs_engine && ((ar_engine && !ar_engine->isRunning()) || !ar_engine_hydraulics_ready))
                    continue;

                v = ar_command_key[i].rotator_inertia.CalcCmdKeyDelay(ar_command_key[i].commandValue, PHYSICS_DT);

                if (v > 0.0f && ar_rotators[rota].engine_coupling > 0.0f)
                    requestpower = true;

                float cf = 1.0f;

                if (ar_rotators[rota].engine_coupling > 0.0f)
                    cf = crankfactor;

                if (ar_command_key[i].rotators[j] > 0)
                    ar_rotators[rota].angle += ar_rotators[rota].rate * v * cf * PHYSICS_DT;
                else
                    ar_rotators[rota].angle -= ar_rotators[rota].rate * v * cf * PHYSICS_DT;

                if (doUpdate || v != 0.0f)
                {
                    ar_rotators[rota].debug_rate = ar_rotators[rota].rate * v * cf;
                }
            }
            if (requestpower)
                requested=true;
        }

        if (ar_engine)
        {
            ar_engine->setHydroPump(work);
            ar_engine->setPrime(requested);
        }

        if (doUpdate && IsPlayerActor(this))
        {
#ifdef USE_OPENAL
            if (active > 0)
            {
                SOUND_START(ar_instance_id, SS_TRIG_PUMP);
                float pump_rpm = 660.0f * (1.0f - (work / (float)active) / 100.0f);
                SOUND_MODULATE(ar_instance_id, SS_MOD_PUMP, pump_rpm);
            }
            else
            {
                SOUND_STOP(ar_instance_id, SS_TRIG_PUMP);
            }
#endif //USE_OPENAL
        }
        // rotators
        for (int i = 0; i < ar_num_rotators; i++)
        {
            // compute rotation axis
            SimVec3 ax1 = ar_nodes[ar_rotators[i].axis1].RelPosition;
            SimVec3 ax2 = ar_nodes[ar_rotators[i].axis2].RelPosition;
            SimVec3 axis = ax1 - ax2;
            axis.normalise();
            // find the reference plane
            SimProjectionPlane pl(axis);
            // for each pairar
            ar_rotators[i].debug_aerror = 0;
            for (int k = 0; k < 2; k++)
            {
                // find the reference vectors
                SimVec3 ref1 = pl.projectVector(ax1 - ar_nodes[ar_rotators[i].nodes1[k]].RelPosition);
                SimVec3 ref2 = pl.projectVector(ax2 - ar_nodes[ar_rotators[i].nodes2[k]].RelPosition);
                float ref1len = ref1.normalise();
                float ref2len = ref2.normalise();
                // theory vector
                SimVec3 th1 = SimRotateAngleAxis(ar_rotators[i].angle + SIM_HALF_PI, axis, ref1);
                // find the angle error
                float aerror = asin(th1.dotProduct(ref2));
                ar_rotators[i].debug_aerror += 0.5f * aerror;
                // exert forces
                float rigidity = ar_rotators[i].force;
                SimVec3 dir1 = ref1.crossProduct(axis);
                SimVec3 dir2 = ref2.crossProduct(axis);

                // simple jitter fix
                if (ref1len <= ar_rotators[i].tolerance)
                    ref1len = 0.0f;
                if (ref2len <= ar_rotators[i].tolerance)
                    ref2len = 0.0f;

                ar_nodes[ar_rotators[i].nodes1[k    ]].Forces += (aerror * ref1len * rigidity) * dir1;
                ar_nodes[ar_rotators[i].nodes2[k    ]].Forces -= (aerror * ref2len * rigidity) * dir2;
                // symmetric
                ar_nodes[ar_rotators[i].nodes1[k + 2]].Forces -= (aerror * ref1len * rigidity) * dir1;
                ar_nodes[ar_rotators[i].nodes2[k + 2]].Forces += (aerror * ref2len * rigidity) * dir2;
            }
        }
    }
}

void Actor::CalcTies()
{
    // go through all ties and process them
    for (std::vector<tie_t>::iterator it = ar_ties.begin(); it != ar_ties.end(); it++)
    {
        // only process tying ties
        if (!it->ti_tying)
            continue;

        // division through zero guard
        if (it->ti_beam->refL == 0 || it->ti_beam->L == 0)
            continue;

        float clen = it->ti_beam->L / it->ti_beam->refL;
        if (clen > it->ti_min_length)
        {
            it->ti_beam->L *= (1.0 - it->ti_contract_speed * PHYSICS_DT / it->ti_beam->L);
        }
        else
        {
            // tying finished, end reached
            it->ti_tying = false;
        }

        // check if we hit a certain force limit, then abort the tying process
        if (fabs(it->ti_beam->stress) > it->ti_max_stress)
        {
            it->ti_tying = false;
        }
    }
}
void Actor::CalcTruckEngine(bool doUpdate)
{
    if (ar_engine)
    {
        ar_engine->UpdateEngine(PHYSICS_DT, doUpdate);
    }
}

void Actor::CalcReplay()
{
    if (m_replay_handler && m_replay_handler->isValid())
    {
        m_replay_handler->onPhysicsStep();
    }
}

bool Actor::CalcForcesEulerPrepare(bool doUpdate)
{
    if (m_ongoing_reset)
        return false;
    if (ar_physics_paused)
        return false;
    if (ar_state != ActorState::LOCAL_SIMULATED)
        return false;

    if (doUpdate)
    {
        //this->hookToggle(-2, HOOK_LOCK, -1);
        ActorLinkingRequest* rq = new ActorLinkingRequest();
        rq->alr_type = ActorLinkingRequestType::HOOK_LOCK;
        rq->alr_actor_instance_id = ar_instance_id;
        rq->alr_hook_group = -2;
        RequestActorLinking(rq);
    }

    this->CalcHooks();
    this->CalcRopes();

    return true;
}

template <size_t L>
void LogNodeId(RoR::Str<L>& msg, node_t* node) // Internal helper
{
    msg << " (index: " << node->pos << ")";
}

template <size_t L>
void LogBeamNodes(RoR::Str<L>& msg, beam_t& beam) // Internal helper
{
    msg << "It was between nodes ";
    LogNodeId(msg, beam.p1);
    msg << " and ";
    LogNodeId(msg, beam.p2);
    msg << ".";
}

void Actor::CalcBeams(bool trigger_hooks)
{
    for (int i = 0; i < ar_num_beams; i++)
    {
        if (!ar_beams[i].bm_disabled && !ar_beams[i].bm_inter_actor)
        {
            // Calculate beam length
            SimVec3 dis = ar_beams[i].p1->RelPosition - ar_beams[i].p2->RelPosition;

            SimReal dislen = dis.squaredLength();
            SimReal inverted_dislen = fast_invSqrt(dislen);

            dislen *= inverted_dislen;

            // Calculate beam's deviation from normal
            SimReal difftoBeamL = dislen - ar_beams[i].L;

            SimReal k = ar_beams[i].k;
            SimReal d = ar_beams[i].d;

            // Calculate beam's rate of change
            float v = (ar_beams[i].p1->Velocity - ar_beams[i].p2->Velocity).dotProduct(dis) * inverted_dislen;

            if (ar_beams[i].bounded == SHOCK1)
            {
                float interp_ratio = 0.0f;

                // Following code interpolates between defined beam parameters and default beam parameters
                if (difftoBeamL > ar_beams[i].longbound * ar_beams[i].L)
                    interp_ratio = difftoBeamL - ar_beams[i].longbound * ar_beams[i].L;
                else if (difftoBeamL < -ar_beams[i].shortbound * ar_beams[i].L)
                    interp_ratio = -difftoBeamL - ar_beams[i].shortbound * ar_beams[i].L;

                if (interp_ratio != 0.0f)
                {
                    // Hard (normal) shock bump
                    float tspring = DEFAULT_SPRING;
                    float tdamp = DEFAULT_DAMP;

                    // Skip camera, wheels or any other shocks which are not generated in a shocks or shocks2 section
                    if (ar_beams[i].bm_type == BEAM_HYDRO)
                    {
                        tspring = ar_beams[i].shock->sbd_spring;
                        tdamp = ar_beams[i].shock->sbd_damp;
                    }

                    k += (tspring - k) * interp_ratio;
                    d += (tdamp - d) * interp_ratio;
                }
            }
            else if (ar_beams[i].bounded == TRIGGER)
            {
                this->CalcTriggers(i, difftoBeamL, trigger_hooks);
            }
            else if (ar_beams[i].bounded == SHOCK2)
            {
                this->CalcShocks2(i, difftoBeamL, k, d, v);
            }
            else if (ar_beams[i].bounded == SHOCK3)
            {
                this->CalcShocks3(i, difftoBeamL, k, d, v);
            }
            else if (ar_beams[i].bounded == SUPPORTBEAM)
            {
                if (difftoBeamL > 0.0f)
                {
                    k = 0.0f;
                    d *= 0.1f;
                    float break_limit = SUPPORT_BEAM_LIMIT_DEFAULT;
                    if (ar_beams[i].longbound > 0.0f)
                    {
                        // This is a supportbeam with a user set break limit, get the user set limit
                        break_limit = ar_beams[i].longbound;
                    }

                    // If support beam is extended the originallength * break_limit, break and disable it
                    if (difftoBeamL > ar_beams[i].L * break_limit)
                    {
                        ar_beams[i].bm_broken = true;
                        ar_beams[i].bm_disabled = true;
                        if (m_beam_break_debug_enabled)
                        {
                            RoR::Str<300> msg;
                            msg << "[RoR|Diag] XXX Support-Beam " << i << " limit extended and broke. "
                                << "Length: " << difftoBeamL << " / max. Length: " << (ar_beams[i].L*break_limit) << ". ";
                            LogBeamNodes(msg, ar_beams[i]);
                            PutActorSystemNotice(msg.ToCStr());
                        }
                    }
                }
            }
            else if (ar_beams[i].bounded == ROPE)
            {
                if (difftoBeamL < 0.0f)
                {
                    k = 0.0f;
                    d *= 0.1f;
                }
            }

            if (trigger_hooks && ar_beams[i].bounded && ar_beams[i].bm_type == BEAM_HYDRO)
            {
                ar_beams[i].debug_k = k * std::abs(difftoBeamL);
                ar_beams[i].debug_d = d * std::abs(v);
                ar_beams[i].debug_v = std::abs(v);
            }

            float slen = -k * difftoBeamL - d * v;
            ar_beams[i].stress = slen;

            // Fast test for deformation
            float len = std::abs(slen);
            if (len > ar_beams[i].minmaxposnegstress)
            {
                if (ar_beams[i].bm_type == BEAM_NORMAL && ar_beams[i].bounded != SHOCK1 && k != 0.0f)
                {
                    // Actual deformation tests
                    if (slen > ar_beams[i].maxposstress && difftoBeamL < 0.0f) // compression
                    {
                        SimReal yield_length = ar_beams[i].maxposstress / k;
                        SimReal deform = difftoBeamL + yield_length * (1.0f - ar_beams[i].plastic_coef);
                        SimReal Lold = ar_beams[i].L;
                        ar_beams[i].L += deform;
                        ar_beams[i].L = std::max(MIN_BEAM_LENGTH, ar_beams[i].L);
                        slen = slen - (slen - ar_beams[i].maxposstress) * 0.5f;
                        len = slen;
                        if (ar_beams[i].L > 0.0f && Lold > ar_beams[i].L)
                        {
                            ar_beams[i].maxposstress *= Lold / ar_beams[i].L;
                            ar_beams[i].minmaxposnegstress = std::min(ar_beams[i].maxposstress, -ar_beams[i].maxnegstress);
                            ar_beams[i].minmaxposnegstress = std::min(ar_beams[i].minmaxposnegstress, ar_beams[i].strength);
                        }
                        // For the compression case we do not remove any of the beam's
                        // strength for structure stability reasons
                        //ar_beams[i].strength += deform * k * 0.5f;
                        if (m_beam_deform_debug_enabled)
                        {
                            RoR::Str<300> msg;
                            msg << "[RoR|Diag] YYY Beam " << i << " just deformed with extension force "
                                << len << " / " << ar_beams[i].strength << ". ";
                            LogBeamNodes(msg, ar_beams[i]);
                            RoR::Log(msg.ToCStr());
                        }
                    }
                    else if (slen < ar_beams[i].maxnegstress && difftoBeamL > 0.0f) // expansion
                    {
                        SimReal yield_length = ar_beams[i].maxnegstress / k;
                        SimReal deform = difftoBeamL + yield_length * (1.0f - ar_beams[i].plastic_coef);
                        SimReal Lold = ar_beams[i].L;
                        ar_beams[i].L += deform;
                        slen = slen - (slen - ar_beams[i].maxnegstress) * 0.5f;
                        len = -slen;
                        if (Lold > 0.0f && ar_beams[i].L > Lold)
                        {
                            ar_beams[i].maxnegstress *= ar_beams[i].L / Lold;
                            ar_beams[i].minmaxposnegstress = std::min(ar_beams[i].maxposstress, -ar_beams[i].maxnegstress);
                            ar_beams[i].minmaxposnegstress = std::min(ar_beams[i].minmaxposnegstress, ar_beams[i].strength);
                        }
                        ar_beams[i].strength -= deform * k;
                        if (m_beam_deform_debug_enabled)
                        {
                            RoR::Str<300> msg;
                            msg << "[RoR|Diag] YYY Beam " << i << " just deformed with extension force "
                                << len << " / " << ar_beams[i].strength << ". ";
                            LogBeamNodes(msg, ar_beams[i]);
                            RoR::Log(msg.ToCStr());
                        }
                    }
                }

                // Test if the beam should break
                if (len > ar_beams[i].strength)
                {
                    // Sound effect.
                    // Sound volume depends on springs stored energy
                    SOUND_MODULATE(ar_instance_id, SS_MOD_BREAK, 0.5 * k * difftoBeamL * difftoBeamL);
                    SOUND_PLAY_ONCE(ar_instance_id, SS_TRIG_BREAK);

                    //Break the beam only when it is not connected to a node
                    //which is a part of a collision triangle and has 2 "live" beams or less
                    //connected to it.
                    if (!((ar_beams[i].p1->nd_cab_node && GetNumActiveConnectedBeams(ar_beams[i].p1->pos) < 3) || (ar_beams[i].p2->nd_cab_node && GetNumActiveConnectedBeams(ar_beams[i].p2->pos) < 3)))
                    {
                        slen = 0.0f;
                        ar_beams[i].bm_broken = true;
                        ar_beams[i].bm_disabled = true;

                        if (m_beam_break_debug_enabled)
                        {
                            RoR::Str<200> msg;
                            msg << "[RoR|Diag] XXX Beam " << i << " just broke with force " << len << " / " << ar_beams[i].strength << ". ";
                            LogBeamNodes(msg, ar_beams[i]);
                            PutActorSystemNotice(msg.ToCStr());
                        }

                        // detachergroup check: beam[i] is already broken, check detacher group# == 0/default skip the check ( performance bypass for beams with default setting )
                        // only perform this check if this is a master detacher beams (positive detacher group id > 0)
                        if (ar_beams[i].detacher_group > 0)
                        {
                            // cycle once through the other beams
                            for (int j = 0; j < ar_num_beams; j++)
                            {
                                // beam[i] detacher group# == checked beams detacher group# -> delete & disable checked beam
                                // do this with all master(positive id) and minor(negative id) beams of this detacher group
                                if (abs(ar_beams[j].detacher_group) == ar_beams[i].detacher_group)
                                {
                                    ar_beams[j].bm_broken = true;
                                    ar_beams[j].bm_disabled = true;
                                    if (m_beam_break_debug_enabled)
                                    {
                                        PutActorSystemNotice(
                                            "Deleting Detacher BeamID: " + std::to_string(j) + ", Detacher Group: " + std::to_string(ar_beams[i].detacher_group)+ ", actor ID: " + std::to_string(ar_instance_id));
                                    }
                                }
                            }
                            // cycle once through all wheeldetachers
                            for (wheeldetacher_t const& wheeldetacher: ar_wheeldetachers)
                            {
                                if (wheeldetacher.wd_detacher_group == ar_beams[i].detacher_group)
                                {
                                    ar_wheels[wheeldetacher.wd_wheel_id].wh_is_detached = true;
                                    if (m_beam_break_debug_enabled)
                                    {
                                        PutActorSystemNotice(
                                            "Detaching wheel ID: " + std::to_string(wheeldetacher.wd_wheel_id) + ", Detacher Group: " + std::to_string(ar_beams[i].detacher_group)+ ", actor ID: " + std::to_string(ar_instance_id));
                                    }
                                }
                            }
                        }
                    }
                    else
                    {
                        ar_beams[i].strength = 2.0f * ar_beams[i].minmaxposnegstress;
                    }

                    // something broke, check buoyant hull
                    for (int mk = 0; mk < ar_num_buoycabs; mk++)
                    {
                        int tmpv = ar_buoycabs[mk] * 3;
                        if (ar_buoycab_types[mk] == Buoyance::BUOY_DRAGONLY)
                            continue;
                        if ((ar_beams[i].p1 == &ar_nodes[ar_cabs[tmpv]] || ar_beams[i].p1 == &ar_nodes[ar_cabs[tmpv + 1]] || ar_beams[i].p1 == &ar_nodes[ar_cabs[tmpv + 2]]) &&
                            (ar_beams[i].p2 == &ar_nodes[ar_cabs[tmpv]] || ar_beams[i].p2 == &ar_nodes[ar_cabs[tmpv + 1]] || ar_beams[i].p2 == &ar_nodes[ar_cabs[tmpv + 2]]))
                        {
                            m_buoyance->sink = true;
                        }
                    }
                }
            }

            // At last update the beam forces
            SimVec3 f = dis;
            f *= (slen * inverted_dislen);
            ar_beams[i].p1->Forces += f;
            ar_beams[i].p2->Forces -= f;
        }
    }
}

void Actor::CalcBeamsInterActor()
{
    for (int i = 0; i < static_cast<int>(ar_inter_beams.size()); i++)
    {
        if (!ar_inter_beams[i]->bm_disabled && ar_inter_beams[i]->bm_inter_actor)
        {
            // Calculate beam length
            SimVec3 dis = ar_inter_beams[i]->p1->AbsPosition - ar_inter_beams[i]->p2->AbsPosition;

            SimReal dislen = dis.squaredLength();
            SimReal inverted_dislen = fast_invSqrt(dislen);

            dislen *= inverted_dislen;

            // Calculate beam's deviation from normal
            SimReal difftoBeamL = dislen - ar_inter_beams[i]->L;

            SimReal k = ar_inter_beams[i]->k;
            SimReal d = ar_inter_beams[i]->d;

            if (ar_inter_beams[i]->bounded == ROPE && difftoBeamL < 0.0f)
            {
                k = 0.0f;
                d *= 0.1f;
            }

            // Calculate beam's rate of change
            SimVec3 v = ar_inter_beams[i]->p1->Velocity - ar_inter_beams[i]->p2->Velocity;

            float slen = -k * (difftoBeamL) - d * v.dotProduct(dis) * inverted_dislen;
            ar_inter_beams[i]->stress = slen;

            // Fast test for deformation
            float len = std::abs(slen);
            if (len > ar_inter_beams[i]->minmaxposnegstress)
            {
                if (ar_inter_beams[i]->bm_type == BEAM_NORMAL && ar_inter_beams[i]->bounded != SHOCK1 && k != 0.0f)
                {
                    // Actual deformation tests
                    if (slen > ar_inter_beams[i]->maxposstress && difftoBeamL < 0.0f) // compression
                    {
                        SimReal yield_length = ar_inter_beams[i]->maxposstress / k;
                        SimReal deform = difftoBeamL + yield_length * (1.0f - ar_inter_beams[i]->plastic_coef);
                        SimReal Lold = ar_inter_beams[i]->L;
                        ar_inter_beams[i]->L += deform;
                        ar_inter_beams[i]->L = std::max(MIN_BEAM_LENGTH, ar_inter_beams[i]->L);
                        slen = slen - (slen - ar_inter_beams[i]->maxposstress) * 0.5f;
                        len = slen;
                        if (ar_inter_beams[i]->L > 0.0f && Lold > ar_inter_beams[i]->L)
                        {
                            ar_inter_beams[i]->maxposstress *= Lold / ar_inter_beams[i]->L;
                            ar_inter_beams[i]->minmaxposnegstress = std::min(ar_inter_beams[i]->maxposstress, -ar_inter_beams[i]->maxnegstress);
                            ar_inter_beams[i]->minmaxposnegstress = std::min(ar_inter_beams[i]->minmaxposnegstress, ar_inter_beams[i]->strength);
                        }
                        // For the compression case we do not remove any of the beam's
                        // strength for structure stability reasons
                        //ar_inter_beams[i]->strength += deform * k * 0.5f;
                        if (m_beam_deform_debug_enabled)
                        {
                            RoR::Str<300> msg;
                            msg << "[RoR|Diag] YYY Beam " << i << " just deformed with extension force "
                                << len << " / " << ar_inter_beams[i]->strength << ". ";
                            LogBeamNodes(msg, (*ar_inter_beams[i]));
                            RoR::Log(msg.ToCStr());
                        }
                    }
                    else if (slen < ar_inter_beams[i]->maxnegstress && difftoBeamL > 0.0f) // expansion
                    {
                        SimReal yield_length = ar_inter_beams[i]->maxnegstress / k;
                        SimReal deform = difftoBeamL + yield_length * (1.0f - ar_inter_beams[i]->plastic_coef);
                        SimReal Lold = ar_inter_beams[i]->L;
                        ar_inter_beams[i]->L += deform;
                        slen = slen - (slen - ar_inter_beams[i]->maxnegstress) * 0.5f;
                        len = -slen;
                        if (Lold > 0.0f && ar_inter_beams[i]->L > Lold)
                        {
                            ar_inter_beams[i]->maxnegstress *= ar_inter_beams[i]->L / Lold;
                            ar_inter_beams[i]->minmaxposnegstress = std::min(ar_inter_beams[i]->maxposstress, -ar_inter_beams[i]->maxnegstress);
                            ar_inter_beams[i]->minmaxposnegstress = std::min(ar_inter_beams[i]->minmaxposnegstress, ar_inter_beams[i]->strength);
                        }
                        ar_inter_beams[i]->strength -= deform * k;
                        if (m_beam_deform_debug_enabled)
                        {
                            RoR::Str<300> msg;
                            msg << "[RoR|Diag] YYY Beam " << i << " just deformed with extension force "
                                << len << " / " << ar_inter_beams[i]->strength << ". ";
                            LogBeamNodes(msg, (*ar_inter_beams[i]));
                            RoR::Log(msg.ToCStr());
                        }
                    }
                }

                // Test if the beam should break
                if (len > ar_inter_beams[i]->strength)
                {
                    // Sound effect.
                    // Sound volume depends on springs stored energy
                    SOUND_MODULATE(ar_instance_id, SS_MOD_BREAK, 0.5 * k * difftoBeamL * difftoBeamL);
                    SOUND_PLAY_ONCE(ar_instance_id, SS_TRIG_BREAK);

                    //Break the beam only when it is not connected to a node
                    //which is a part of a collision triangle and has 2 "live" beams or less
                    //connected to it.
                    if (!((ar_inter_beams[i]->p1->nd_cab_node && GetNumActiveConnectedBeams(ar_inter_beams[i]->p1->pos) < 3) || (ar_inter_beams[i]->p2->nd_cab_node && GetNumActiveConnectedBeams(ar_inter_beams[i]->p2->pos) < 3)))
                    {
                        slen = 0.0f;
                        ar_inter_beams[i]->bm_broken = true;
                        ar_inter_beams[i]->bm_disabled = true;

                        if (m_beam_break_debug_enabled)
                        {
                            RoR::Str<200> msg;
                            msg << "Beam " << i << " just broke with force " << len << " / " << ar_inter_beams[i]->strength << ". ";
                            LogBeamNodes(msg, (*ar_inter_beams[i]));
                            PutActorSystemNotice(msg.ToCStr());
                        }
                    }
                    else
                    {
                        ar_inter_beams[i]->strength = 2.0f * ar_inter_beams[i]->minmaxposnegstress;
                    }
                }
            }

            // At last update the beam forces
            SimVec3 f = dis;
            f *= (slen * inverted_dislen);
            ar_inter_beams[i]->p1->Forces += f;
            ar_inter_beams[i]->p2->Forces -= f;
        }
    }
}

void Actor::CalcNodes()
{
    const auto water = GetTerrainWater();
    const float gravity = GetTerrainGravity();
    m_water_contact = false;

    for (NodeNum_t i = 0; i < ar_num_nodes; i++)
    {
        // COLLISION
        if (!ar_nodes[i].nd_no_ground_contact)
        {
            SimVec3 oripos = ar_nodes[i].AbsPosition;
            bool contacted = TerrainGroundCollision(&ar_nodes[i], PHYSICS_DT);
            contacted = contacted | TerrainNodeCollision(&ar_nodes[i], PHYSICS_DT);
            ar_nodes[i].nd_has_ground_contact = contacted;
            if (ar_nodes[i].nd_has_ground_contact || ar_nodes[i].nd_has_mesh_contact)
            {
                ar_last_fuzzy_ground_model = ar_nodes[i].nd_last_collision_gm;
                // Reverts: commit/d11a88142f737528638bd357c38d717c85cebba6#diff-4003254e55aec2c60d21228f375f2a2dL1153
                // Fixes: Gavril Omega Six sliding on ground on the simple2 spawn
                // ar_nodes[i].AbsPosition - oripos is always zero ... dark floating point magic
                ar_nodes[i].RelPosition += ar_nodes[i].AbsPosition - oripos;
            }
        }

        if (i == ar_main_camera_node_pos)
        {
            // record g forces on cameras
            m_camera_gforces_accu += ar_nodes[i].Forces / ar_nodes[i].mass;
        }

        // integration
        if (!ar_nodes[i].nd_immovable)
        {
            ar_nodes[i].Velocity += ar_nodes[i].Forces / ar_nodes[i].mass * PHYSICS_DT;
            ar_nodes[i].RelPosition += ar_nodes[i].Velocity * PHYSICS_DT;
            ar_nodes[i].AbsPosition = ar_origin;
            ar_nodes[i].AbsPosition += ar_nodes[i].RelPosition;
        }

        // prepare next loop (optimisation)
        // we start forces from zero
        // start with gravity
        ar_nodes[i].Forces = SimVec3(0, ar_nodes[i].mass * gravity, 0);

        SimReal approx_speed = approx_sqrt(ar_nodes[i].Velocity.squaredLength());

        // anti-explsion guard (mach 20)
        if (approx_speed > 6860 && !m_ongoing_reset)
        {
            ActorModifyRequest* rq = new ActorModifyRequest; // actor exploded, schedule reset
            rq->amr_actor = this->ar_instance_id;
            rq->amr_type = ActorModifyRequest::Type::RESET_ON_SPOT;
            RequestActorModify(rq);
            m_ongoing_reset = true;
        }

        if (m_fusealge_airfoil)
        {
            // aerodynamics on steroids!
            ar_nodes[i].Forces += ar_fusedrag;
        }
        else if (!ar_disable_aerodyn_turbulent_drag)
        {
            // add viscous drag (turbulent model)
            SimReal defdragxspeed = DEFAULT_DRAG * approx_speed;
            SimVec3 drag = -defdragxspeed * ar_nodes[i].Velocity;
            // plus: turbulences
            SimReal maxtur = defdragxspeed * approx_speed * 0.005f;
            // The three PRNG draws were constructor arguments, whose evaluation
            // order is unspecified and differs between MSVC and Clang - the
            // only compiler-dependent behavior found in this loop (V-71).
            // Hoisting pins the x,y,z draw order; the draws are i.i.d. noise,
            // so this reindexes the turbulence stream, nothing more.
            SimReal turb_x = frand_11();
            SimReal turb_y = frand_11();
            SimReal turb_z = frand_11();
            drag += maxtur * SimVec3(turb_x, turb_y, turb_z);
            ar_nodes[i].Forces += drag;
        }

        if (water)
        {
            const bool is_under_water = water->IsUnderWater(ToVec3(ar_nodes[i].AbsPosition));
            if (is_under_water)
            {
                m_water_contact = true;
                if (ar_num_buoycabs == 0)
                {
                    // water drag (turbulent)
                    ar_nodes[i].Forces -= (DEFAULT_WATERDRAG * approx_speed) * ar_nodes[i].Velocity;
                    // basic buoyance
                    ar_nodes[i].Forces += ar_nodes[i].buoyancy * SimVec3(0.0f, 1.0f, 0.0f);
                }
                // engine stall
                if (i == ar_cinecam_node[0] && ar_engine)
                {
                    ar_engine->stopEngine();
                }
            }
            ar_nodes[i].nd_under_water = is_under_water;
        }
    }
}

bool TestNodeEventBoxCollision(const node_t& node, collision_box_t* cbox)
{
    // Test eventbox collision and extra 'only wheel nodes' filtering condition
    // ------------------------------------------------------------------------

    return TerrainIsInsideEventBox(node, cbox)
        && (cbox->event_filter != EVENT_TRUCK_WHEELS || node.nd_tyre_node);
}

void Actor::CalcEventBoxes()
{
    // Assumption: node positions and bounding boxes are up to date.
    // First, find all collision boxes which this actor's bounding box touches (potential collisions)
    // For each potential collision box:
    // * if a collision was already recorded, test the recorded node. If still colliding, do nothing.
    // * otherwise loop nodes until collision is found. If not, clear the collision record.
    // ----------------------------------------------------------------------------------------------

    m_potential_eventboxes.clear();
    TerrainFindPotentialEventBoxes(this, m_potential_eventboxes);

    for (collision_box_t* cbox : m_potential_eventboxes)
    {
        // Find existing collision record
        bool has_collision = false;
        bool do_callback_enter = true;
        bool do_callback_exit = false;
        auto itor = m_active_eventboxes.begin();
        while (itor != m_active_eventboxes.end())
        {
            if (itor->first == cbox)
            {
                // Existing record found - check if the node still collides
                has_collision = TestNodeEventBoxCollision(ar_nodes[itor->second], cbox);
                if (!has_collision)
                {
                    // Erase the collision record
                    itor = m_active_eventboxes.erase(itor);
                    // Prevent invoking the same ENTER callback again
                    do_callback_enter = false;
                    do_callback_exit = true;
                }
                break;
            }
            else
            {
                itor++;
            }
        }

        if (!has_collision)
        {
            // Find if any node collides
            for (NodeNum_t i = 0; i < ar_num_nodes; i++)
            {
                has_collision = TestNodeEventBoxCollision(ar_nodes[i], cbox);
                if (has_collision)
                {
                    do_callback_exit = false;
                    // Add new collision record
                    m_active_eventboxes.push_back(std::make_pair(cbox, i));
                    // Do the script callback
                    if (do_callback_enter)
                    {
                        // IMPORTANT - this function is executed under physics thread pool, do not run script callbacks synchronously!
                        eventsource_t& eventsource = GetTerrainEventSource(cbox->eventsourcenum);

                        // The classic optional per-object script handler.
                        ScriptCallbackArgs* args = new ScriptCallbackArgs( &eventsource, i );
                        QueueScriptCallback(args);

                        // The new EVENTBOX_ENTER event.
                        TriggerScriptEventAsync(SE_EVENTBOX_ENTER, 0, ar_instance_id, ar_nodes[i].pos, 0, eventsource.es_instance_name, eventsource.es_box_name, "", "");
                    }
                    break;
                }
            }
        }

        if (do_callback_exit)
        {
            // IMPORTANT - this function is executed under physics thread pool, do not run script callbacks synchronously!
            const eventsource_t& eventsource = GetTerrainEventSource(cbox->eventsourcenum);
            TriggerScriptEventAsync(SE_EVENTBOX_EXIT, 0, ar_instance_id, 0, 0, eventsource.es_instance_name, eventsource.es_box_name, "", "");
        }
    }
}

void Actor::CalcHooks()
{
    //locks - this is not active in network mode
    for (std::vector<hook_t>::iterator it = ar_hooks.begin(); it != ar_hooks.end(); it++)
    {
        //we need to do this here to avoid countdown speedup by triggers
        it->hk_timer = std::max(0.0f, it->hk_timer - PHYSICS_DT);

        if (it->hk_lock_node && it->hk_locked == PRELOCK)
        {
            if (it->hk_beam->L < it->hk_min_length)
            {
                //shortlimit reached -> status LOCKED
                it->hk_locked = LOCKED;
            }
            else
            {
                //shorten the connecting beam slowly to locking minrange
                if (it->hk_beam->L > it->hk_lockspeed && fabs(it->hk_beam->stress) < it->hk_maxforce)
                {
                    it->hk_beam->L = (it->hk_beam->L - it->hk_lockspeed);
                }
                else
                {
                    if (fabs(it->hk_beam->stress) < it->hk_maxforce)
                    {
                        it->hk_beam->L = 0.001f;
                        //locking minrange or stress exeeded -> status LOCKED
                        it->hk_locked = LOCKED;
                    }
                    else
                    {
                        if (it->hk_nodisable)
                        {
                            //force exceed, but beam is set to nodisable, just lock it in this position
                            it->hk_locked = LOCKED;
                        }
                        else
                        {
                            //force exceeded, reset the hook node
                            ActorLinkingRequest* rq = new ActorLinkingRequest();
                            rq->alr_actor_instance_id = ar_instance_id;
                            rq->alr_type = ActorLinkingRequestType::HOOK_UNLOCK;
                            RequestActorLinking(rq);
                        }
                    }
                }
            }
        }
    }
}

void Actor::CalcRopes()
{
    for (auto r : ar_ropes)
    {
        if (r.rp_locked == LOCKED && r.rp_locked_ropable)
        {
            auto locked_node = r.rp_locked_ropable->node;
            r.rp_beam->p2->AbsPosition = locked_node->AbsPosition;
            r.rp_beam->p2->RelPosition = locked_node->AbsPosition - ar_origin;
            r.rp_beam->p2->Velocity    = locked_node->Velocity;
            locked_node->Forces       += r.rp_beam->p2->Forces;
            r.rp_beam->p2->Forces      = SimVec3(0.0f, 0.0f, 0.0f);
        }
    }
}

// ===========================================================================
// Members relocated from Actor.cpp (V-70). These are solver code called from
// the force loop; moving their definitions here (a TU move, no behavior
// change - see the ActorSlideNode.cpp precedent) lets the standalone build
// run them. Do not edit as part of unrelated Actor.cpp work.
// ===========================================================================

SimVec3 Actor::getDirection()
{
    // Same nVidia-SDK quaternion rotate OGRE's operator* performs.
    return SimQuatRotate(ar_main_camera_dir_corr, this->GetCameraDir());
}

float Actor::getRotation()
{
    if (ar_state == ActorState::DISPOSED)
        return 0.f;

    SimVec3 dir = getDirection();

    return atan2(dir.dotProduct(SimVec3(1.0f, 0.0f, 0.0f)), dir.dotProduct(-SimVec3(0.0f, 0.0f, 1.0f)));
}

int Actor::GetNumActiveConnectedBeams(int nodeid)
{
    int totallivebeams = 0;
    for (unsigned int ni = 0; ni < ar_node_to_beam_connections[nodeid].size(); ++ni)
    {
        if (!ar_beams[ar_node_to_beam_connections[nodeid][ni]].bm_disabled && !ar_beams[ar_node_to_beam_connections[nodeid][ni]].bounded)
            totallivebeams++;
    }
    return totallivebeams;
}

static const RoR::Vec3 BOUNDING_BOX_PADDING(0.05f, 0.05f, 0.05f);

inline void PadBoundingBox(RoR::SimAxisAlignedBox& box) // Internal helper
{
    box.setMinimum(box.getMinimum() - BOUNDING_BOX_PADDING);
    box.setMaximum(box.getMaximum() + BOUNDING_BOX_PADDING);
}

void Actor::UpdateBoundingBoxes()
{
    // Reset
    ar_bounding_box.setNull();
    ar_predicted_bounding_box.setNull();
    ar_evboxes_bounding_box.setNull();
    for (size_t i = 0; i < ar_collision_bounding_boxes.size(); ++i)
    {
        ar_collision_bounding_boxes[i].setNull();
        ar_predicted_coll_bounding_boxes[i].setNull();
    }

    // To avoid performance choking by overstretched bounding box (happens when vehicle drops some nodes),
    // we set a maximum distance limit from the main camera.
    const float CABNODE_MAX_CAMDIST = 15.f;
    const SimVec3 mainCamPos = ar_nodes[ar_main_camera_node_pos].RelPosition;

    // Update
    for (int i = 0; i < ar_num_nodes; i++)
    {
        SimVec3 vel = ar_nodes[i].Velocity;
        SimVec3 pos = ar_nodes[i].AbsPosition;
        int16_t cid = ar_nodes[i].nd_coll_bbox_id;

        ar_bounding_box.merge(ToVec3(pos));                          // Current box
        if (mainCamPos.squaredDistance(ar_nodes[i].RelPosition) < (CABNODE_MAX_CAMDIST*CABNODE_MAX_CAMDIST))
        {
            ar_evboxes_bounding_box.merge(ToVec3(pos));
        }
        ar_predicted_bounding_box.merge(ToVec3(pos));                // Predicted box (current position)
        ar_predicted_bounding_box.merge(ToVec3(pos + vel));          // Predicted box (future position)
        if (cid != node_t::INVALID_BBOX)
        {
            ar_collision_bounding_boxes[cid].merge(ToVec3(pos));
            ar_predicted_coll_bounding_boxes[cid].merge(ToVec3(pos));
            ar_predicted_coll_bounding_boxes[cid].merge(ToVec3(pos + vel));
        }
    }

    // Finalize - add padding
    PadBoundingBox(ar_bounding_box);
    PadBoundingBox(ar_predicted_bounding_box);
    for (size_t i = 0; i < ar_collision_bounding_boxes.size(); ++i)
    {
        PadBoundingBox(ar_collision_bounding_boxes[i]);
        PadBoundingBox(ar_predicted_coll_bounding_boxes[i]);
    }
}

void Actor::CalcAnimators(hydrobeam_t const& hydrobeam, float &cstate, int &div)
{
    // boat rudder
    if (hydrobeam.hb_anim_flags & ANIM_FLAG_BRUDDER)
    {
        int spi;
        float ctmp = 0.0f;
        for (spi = 0; spi < ar_num_screwprops; spi++)
            if (ar_screwprops[spi])
                ctmp += ar_screwprops[spi]->getRudder();

        if (spi > 0)
            ctmp = ctmp / spi;
        cstate = ctmp;
        div++;
    }

    // boat throttle
    if (hydrobeam.hb_anim_flags & ANIM_FLAG_BTHROTTLE)
    {
        int spi;
        float ctmp = 0.0f;
        for (spi = 0; spi < ar_num_screwprops; spi++)
            if (ar_screwprops[spi])
                ctmp += ar_screwprops[spi]->getThrottle();

        if (spi > 0)
            ctmp = ctmp / spi;
        cstate = ctmp;
        div++;
    }

    // differential lock status
    if (hydrobeam.hb_anim_flags & ANIM_FLAG_DIFFLOCK)
    {
        if (m_num_wheel_diffs && m_wheel_diffs[0])
        {
            String name = m_wheel_diffs[0]->GetDifferentialTypeName();
            if (name == "Open")
                cstate = 0.0f;
            if (name == "Split")
                cstate = 0.5f;
            if (name == "Locked")
                cstate = 1.0f;
        }
        else // no axles/diffs avail, mode is split by default
            cstate = 0.5f;

        div++;
    }

    // heading
    if (hydrobeam.hb_anim_flags & ANIM_FLAG_HEADING)
    {
        float heading = getRotation();
        // rad2deg limitedrange  -1 to +1
        cstate = (heading * 57.29578f) / 360.0f;
        div++;
    }

    // torque
    if (ar_engine && hydrobeam.hb_anim_flags & ANIM_FLAG_TORQUE)
    {
        float torque = ar_engine->getCrankFactor();
        if (torque <= 0.0f)
            torque = 0.0f;
        if (torque >= ar_anim_previous_crank)
            cstate -= torque / 10.0f;
        else
            cstate = 0.0f;

        if (cstate <= -1.0f)
            cstate = -1.0f;
        ar_anim_previous_crank = torque;
        div++;
    }

    // shifterseq, to amimate sequentiell shifting
    if (ar_engine && (hydrobeam.hb_anim_flags & ANIM_FLAG_SHIFTER) && hydrobeam.hb_anim_param == 3.0f)
    {

        int shifter = ar_engine->getGear();
        if (shifter > m_previous_gear)
        {
            cstate = 1.0f;
            ar_anim_shift_timer = 0.2f;
        }
        if (shifter < m_previous_gear)
        {
            cstate = -1.0f;
            ar_anim_shift_timer = -0.2f;
        }
        m_previous_gear = shifter;

        if (ar_anim_shift_timer > 0.0f)
        {
            cstate = 1.0f;
            ar_anim_shift_timer -= PHYSICS_DT;
            if (ar_anim_shift_timer < 0.0f)
                ar_anim_shift_timer = 0.0f;
        }
        if (ar_anim_shift_timer < 0.0f)
        {
            cstate = -1.0f;
            ar_anim_shift_timer += PHYSICS_DT;
            if (ar_anim_shift_timer > 0.0f)
                ar_anim_shift_timer = 0.0f;
        }

        div++;
    }

    // shifterman1, left/right
    if (ar_engine && (hydrobeam.hb_anim_flags & ANIM_FLAG_SHIFTER) && hydrobeam.hb_anim_param == 1.0f)
    {
        int shifter = ar_engine->getGear();
        if (!shifter)
        {
            cstate = -0.5f;
        }
        else if (shifter < 0)
        {
            cstate = 1.0f;
        }
        else
        {
            cstate -= int((shifter - 1.0) / 2.0);
        }
        div++;
    }

    // shifterman2, up/down
    if (ar_engine && (hydrobeam.hb_anim_flags & ANIM_FLAG_SHIFTER) && hydrobeam.hb_anim_param == 2.0f)
    {
        int shifter = ar_engine->getGear();
        cstate = 0.5f;
        if (shifter < 0)
        {
            cstate = 1.0f;
        }
        if (shifter > 0)
        {
            cstate = shifter % 2;
        }
        div++;
    }

    // shifterlinear, to amimate cockpit gearselect gauge and autotransmission stick
    if (ar_engine && (hydrobeam.hb_anim_flags & ANIM_FLAG_SHIFTER) && hydrobeam.hb_anim_param == 4.0f)
    {
        int shifter = ar_engine->getGear();
        int numgears = ar_engine->getNumGears();
        cstate -= (shifter + 2.0) / (numgears + 2.0);
        div++;
    }

    // parking brake
    if (hydrobeam.hb_anim_flags & ANIM_FLAG_PBRAKE)
    {
        float pbrake = ar_parking_brake;
        cstate -= pbrake;
        div++;
    }

    // speedo ( scales with speedomax )
    if (hydrobeam.hb_anim_flags & ANIM_FLAG_SPEEDO)
    {
        float speedo = ar_wheel_speed / ar_guisettings_speedo_max_kph;
        cstate -= speedo * 3.0f;
        div++;
    }

    // engine tacho ( scales with maxrpm, default is 3500 )
    if (ar_engine && hydrobeam.hb_anim_flags & ANIM_FLAG_TACHO)
    {
        float tacho = ar_engine->getRPM() / ar_engine->getShiftUpRPM();
        cstate -= tacho;
        div++;
    }

    // turbo
    if (ar_engine && hydrobeam.hb_anim_flags & ANIM_FLAG_TURBO)
    {
        float turbo = ar_engine->getTurboPSI() * 3.34;
        cstate -= turbo / 67.0f;
        div++;
    }

    // brake
    if (hydrobeam.hb_anim_flags & ANIM_FLAG_BRAKE)
    {
        cstate -= ar_brake;
        div++;
    }

    // accelerator
    if (ar_engine && hydrobeam.hb_anim_flags & ANIM_FLAG_ACCEL)
    {
        float accel = ar_engine->getAcc();
        cstate -= accel + 0.06f;
        //( small correction, get acc is nver smaller then 0.06.
        div++;
    }

    // clutch
    if (ar_engine && hydrobeam.hb_anim_flags & ANIM_FLAG_CLUTCH)
    {
        float clutch = ar_engine->getClutch();
        cstate -= fabs(1.0f - clutch);
        div++;
    }

    // aeroengines (hb_anim_param is the engine index)
    if ((int)hydrobeam.hb_anim_param < ar_num_aeroengines)
    {
        int aenum = (int)hydrobeam.hb_anim_param;
        if (hydrobeam.hb_anim_flags & ANIM_FLAG_RPM)
        {
            float angle;
            float pcent = ar_aeroengines[aenum]->getRPMpc();
            if (pcent < 60.0)
                angle = -5.0 + pcent * 1.9167;
            else if (pcent < 110.0)
                angle = 110.0 + (pcent - 60.0) * 4.075;
            else
                angle = 314.0;
            cstate -= angle / 314.0f;
            div++;
        }
        if (hydrobeam.hb_anim_flags & ANIM_FLAG_THROTTLE)
        {
            float throttle = ar_aeroengines[aenum]->getThrottle();
            cstate -= throttle;
            div++;
        }

        if (hydrobeam.hb_anim_flags & ANIM_FLAG_AETORQUE)
            if (ar_aeroengines[aenum]->getType() == AeroEngineType::AE_XPROP)
            {
                Turboprop* tp = (Turboprop*)ar_aeroengines[aenum].GetRef();
                cstate = (100.0 * tp->indicated_torque / tp->max_torque) / 120.0f;
                div++;
            }

        if (hydrobeam.hb_anim_flags & ANIM_FLAG_AEPITCH)
            if (ar_aeroengines[aenum]->getType() == AeroEngineType::AE_XPROP)
            {
                Turboprop* tp = (Turboprop*)ar_aeroengines[aenum].GetRef();
                cstate = tp->pitch / 120.0f;
                div++;
            }

        if (hydrobeam.hb_anim_flags & ANIM_FLAG_AESTATUS)
        {
            if (!ar_aeroengines[aenum]->getIgnition())
                cstate = 0.0f;
            else
                cstate = 0.5f;
            if (ar_aeroengines[aenum]->isFailed())
                cstate = 1.0f;
            div++;
        }
    }

    // airspeed indicator
    if (hydrobeam.hb_anim_flags & ANIM_FLAG_AIRSPEED)
    {
        float ground_speed_kt = ar_nodes[0].Velocity.length() * 1.9438;
        float altitude = ar_nodes[0].AbsPosition.y;
        float sea_level_pressure = 101325; //in Pa
        float airpressure = sea_level_pressure * pow(1.0 - 0.0065 * altitude / 288.15, 5.24947); //in Pa
        float airdensity = airpressure * 0.0000120896;//1.225 at sea level
        float kt = ground_speed_kt * sqrt(airdensity / 1.225);
        cstate -= kt / 100.0f;
        div++;
    }

    // vvi indicator
    if (hydrobeam.hb_anim_flags & ANIM_FLAG_VVI)
    {
        float vvi = ar_nodes[0].Velocity.y * 196.85;
        // limit vvi scale to +/- 6m/s
        cstate -= vvi / 6000.0f;
        if (cstate >= 1.0f)
            cstate = 1.0f;
        if (cstate <= -1.0f)
            cstate = -1.0f;
        div++;
    }

    // altimeter
    if (hydrobeam.hb_anim_flags & ANIM_FLAG_ALTIMETER)
    {
        //altimeter indicator 1k oscillating
        if (hydrobeam.hb_anim_param == 3.0f)
        {
            float altimeter = (ar_nodes[0].AbsPosition.y * 1.1811) / 360.0f;
            int alti_int = int(altimeter);
            float alti_mod = (altimeter - alti_int);
            cstate -= alti_mod;
        }

        //altimeter indicator 10k oscillating
        if (hydrobeam.hb_anim_param == 2.0f)
        {
            float alti = ar_nodes[0].AbsPosition.y * 1.1811 / 3600.0f;
            int alti_int = int(alti);
            float alti_mod = (alti - alti_int);
            cstate -= alti_mod;
            if (cstate <= -1.0f)
                cstate = -1.0f;
        }

        //altimeter indicator 100k limited
        if (hydrobeam.hb_anim_param == 1.0f)
        {
            float alti = ar_nodes[0].AbsPosition.y * 1.1811 / 36000.0f;
            cstate -= alti;
            if (cstate <= -1.0f)
                cstate = -1.0f;
        }
        div++;
    }

    // AOA
    if (hydrobeam.hb_anim_flags & ANIM_FLAG_AOA)
    {
        float aoa = 0;
        if (ar_num_wings > 4)
            aoa = (ar_wings[4].fa->aoa) / 25.0f;
        if ((ar_nodes[0].Velocity.length() * 1.9438) < 10.0f)
            aoa = 0;
        cstate -= aoa;
        if (cstate <= -1.0f)
            cstate = -1.0f;
        if (cstate >= 1.0f)
            cstate = 1.0f;
        div++;
    }

    // roll
    if (hydrobeam.hb_anim_flags & ANIM_FLAG_ROLL)
    {
        SimVec3 rollv = this->GetCameraRoll();
        SimVec3 dirv = this->GetCameraDir();
        SimVec3 upv = dirv.crossProduct(-rollv);
        float rollangle = asin(rollv.dotProduct(SimVec3(0.0f, 1.0f, 0.0f)));
        // rad to deg
        rollangle = rollangle * SIM_RAD2DEG; // Math::RadiansToDegrees
        // flip to other side when upside down
        if (upv.y < 0)
            rollangle = 180.0f - rollangle;
        cstate = rollangle / 180.0f;
        // data output is -0.5 to 1.5, normalize to -1 to +1 without changing the zero position.
        // this is vital for the animator beams and does not effect the animated props
        if (cstate >= 1.0f)
            cstate = cstate - 2.0f;
        div++;
    }

    // pitch
    if (hydrobeam.hb_anim_flags & ANIM_FLAG_PITCH)
    {
        SimVec3 dirv = this->GetCameraDir();
        float pitchangle = asin(dirv.dotProduct(SimVec3(0.0f, 1.0f, 0.0f)));
        // radian to degrees with a max cstate of +/- 1.0
        cstate = ((pitchangle * SIM_RAD2DEG) / 90.0f); // Math::RadiansToDegrees
        div++;
    }

    // airbrake
    if (hydrobeam.hb_anim_flags & ANIM_FLAG_AIRBRAKE)
    {
        float airbrake = ar_airbrake_intensity;
        // cstate limited to -1.0f
        cstate -= airbrake / 5.0f;
        div++;
    }

    // flaps
    if (hydrobeam.hb_anim_flags & ANIM_FLAG_FLAP)
    {
        float flaps = FLAP_ANGLES[ar_aerial_flap];
        // cstate limited to -1.0f
        cstate = flaps;
        div++;
    }
}

void Actor::CalcCabCollisions()
{
    for (int i = 0; i < ar_num_nodes; i++)
    {
        ar_nodes[i].nd_has_mesh_contact = false;
    }
    if (m_intra_point_col_detector != nullptr)
    {
        m_intra_point_col_detector->UpdateIntraPoint(*m_actor_manager);
        ResolveIntraActorCollisions(PHYSICS_DT,
            *m_intra_point_col_detector,
            ar_num_collcabs,
            ar_collcabs,
            ar_cabs,
            ar_intra_collcabrate,
            ar_nodes,
            ar_collision_range,
            *ar_submesh_ground_model);
    }
}

void Actor::CalcShocks2(int i, SimReal difftoBeamL, SimReal& k, SimReal& d, SimReal v)
{
    if (v > 0) // Extension
    {
        k = ar_beams[i].shock->springout;
        d = ar_beams[i].shock->dampout;
        // add progression
        float logafactor = 1.0f;
        if (ar_beams[i].longbound != 0.0f)
        {
            logafactor = difftoBeamL / (ar_beams[i].longbound * ar_beams[i].L);
            logafactor = std::min(logafactor * logafactor, 1.0f);
        }
        k += ar_beams[i].shock->sprogout * k * logafactor;
        d += ar_beams[i].shock->dprogout * d * logafactor;
    }
    else // Compression
    {
        k = ar_beams[i].shock->springin;
        d = ar_beams[i].shock->dampin;
        // add progression
        float logafactor = 1.0f;
        if (ar_beams[i].shortbound != 0.0f)
        {
            logafactor = difftoBeamL / (ar_beams[i].shortbound * ar_beams[i].L);
            logafactor = std::min(logafactor * logafactor, 1.0f);
        }
        k += ar_beams[i].shock->sprogin * k * logafactor;
        d += ar_beams[i].shock->dprogin * d * logafactor;
    }
    if (ar_beams[i].shock->flags & SHOCK_FLAG_SOFTBUMP)
    {
        // soft bump shocks
        float beamsLep = ar_beams[i].L * 0.8f;
        float longboundprelimit = ar_beams[i].longbound * beamsLep;
        float shortboundprelimit = -ar_beams[i].shortbound * beamsLep;
        if (difftoBeamL > longboundprelimit)
        {
            // reset to longbound progressive values (oscillating beam workaround)
            k = ar_beams[i].shock->springout;
            d = ar_beams[i].shock->dampout;
            // add progression
            float logafactor = 1.0f;
            if (ar_beams[i].longbound != 0.0f)
            {
                logafactor = difftoBeamL / (ar_beams[i].longbound * ar_beams[i].L);
                logafactor = std::min(logafactor * logafactor, 1.0f);
            }
            k += ar_beams[i].shock->sprogout * k * logafactor;
            d += ar_beams[i].shock->dprogout * d * logafactor;
            // add shortbump progression
            logafactor = 1.0f;
            if (ar_beams[i].longbound != 0.0f)
            {
                logafactor = ((difftoBeamL - longboundprelimit) * 5.0f) / (ar_beams[i].longbound * ar_beams[i].L);
                logafactor = std::min(logafactor * logafactor, 1.0f);
            }
            k += (k + 100.0f) * ar_beams[i].shock->sprogout * logafactor;
            d += (d + 100.0f) * ar_beams[i].shock->dprogout * logafactor;
            if (v < 0)
            // rebound mode..get new values
            {
                k = ar_beams[i].shock->springin;
                d = ar_beams[i].shock->dampin;
            }
        }
        else if (difftoBeamL < shortboundprelimit)
        {
            // reset to shortbound progressive values (oscillating beam workaround)
            k = ar_beams[i].shock->springin;
            d = ar_beams[i].shock->dampin;
            // add progression
            float logafactor = 1.0f;
            if (ar_beams[i].shortbound != 0.0f)
            {
                logafactor = difftoBeamL / (ar_beams[i].shortbound * ar_beams[i].L);
                logafactor = std::min(logafactor * logafactor, 1.0f);
            }
            k += ar_beams[i].shock->sprogin * k * logafactor;
            d += ar_beams[i].shock->dprogin * d * logafactor;
            // add shortbump progression
            logafactor = 1.0f;
            if (ar_beams[i].shortbound != 0.0f)
            {
                logafactor = ((difftoBeamL - shortboundprelimit) * 5.0f) / (ar_beams[i].shortbound * ar_beams[i].L);
                logafactor = std::min(logafactor * logafactor, 1.0f);
            }
            k += (k + 100.0f) * ar_beams[i].shock->sprogout * logafactor;
            d += (d + 100.0f) * ar_beams[i].shock->dprogout * logafactor;
            if (v > 0)
            // rebound mode..get new values
            {
                k = ar_beams[i].shock->springout;
                d = ar_beams[i].shock->dampout;
            }
        }
        if (difftoBeamL > ar_beams[i].longbound * ar_beams[i].L || difftoBeamL < -ar_beams[i].shortbound * ar_beams[i].L)
        {
            // block reached...hard bump in soft mode with 4x default damping
            k = std::max(k, ar_beams[i].shock->sbd_spring);
            d = std::max(d, ar_beams[i].shock->sbd_damp);
        }
    }
    else if (difftoBeamL > ar_beams[i].longbound * ar_beams[i].L || difftoBeamL < -ar_beams[i].shortbound * ar_beams[i].L)
    {
        // hard (normal) shock bump
        k = ar_beams[i].shock->sbd_spring;
        d = ar_beams[i].shock->sbd_damp;
    }
}

void Actor::CalcShocks3(int i, SimReal difftoBeamL, SimReal &k, SimReal& d, SimReal v)
{
    if (difftoBeamL > ar_beams[i].longbound * ar_beams[i].L)
    {
        float interp_ratio =  difftoBeamL - ar_beams[i].longbound  * ar_beams[i].L;
        k += (ar_beams[i].shock->sbd_spring - k) * interp_ratio;
        d += (ar_beams[i].shock->sbd_damp   - d) * interp_ratio;
    }
    else if (difftoBeamL < -ar_beams[i].shortbound * ar_beams[i].L)
    {
        float interp_ratio = -difftoBeamL - ar_beams[i].shortbound * ar_beams[i].L;
        k += (ar_beams[i].shock->sbd_spring - k) * interp_ratio;
        d += (ar_beams[i].shock->sbd_damp   - d) * interp_ratio;
    }
    else if (v > 0) // Extension
    {
        v = std::max(std::min(std::abs(v), +20.0f), +0.15f); // Math::Clamp's audited max(min()) order
        k = ar_beams[i].shock->springout;
        d = ar_beams[i].shock->dampout * ar_beams[i].shock->dslowout * std::min(v,        ar_beams[i].shock->splitout) +
            ar_beams[i].shock->dampout * ar_beams[i].shock->dfastout * std::max(0.0f, v - ar_beams[i].shock->splitout);
        d /= v;
    }
    else if (v < 0) // Compression
    {
        v = std::max(std::min(std::abs(v), +20.0f), +0.15f); // Math::Clamp's audited max(min()) order
        k = ar_beams[i].shock->springin;
        d = ar_beams[i].shock->dampin  * ar_beams[i].shock->dslowin  * std::min(v,        ar_beams[i].shock->splitin ) +
            ar_beams[i].shock->dampin  * ar_beams[i].shock->dfastin  * std::max(0.0f, v - ar_beams[i].shock->splitin );
        d /= v;
    }
}

void Actor::CalcTriggers(int i, SimReal difftoBeamL, bool trigger_hooks)
{
    if ((ar_beams[i].shock->flags & SHOCK_FLAG_ISTRIGGER) && ar_beams[i].shock->trigger_enabled) // this is a trigger and its enabled
    {
        const float dt = PHYSICS_DT;

        if (difftoBeamL > ar_beams[i].longbound * ar_beams[i].L || difftoBeamL < -ar_beams[i].shortbound * ar_beams[i].L) // that has hit boundary
        {
            ar_beams[i].shock->trigger_switch_state -= dt;
            if (ar_beams[i].shock->trigger_switch_state <= 0.0f) // emergency release for dead-switched trigger
                ar_beams[i].shock->trigger_switch_state = 0.0f;
            if (ar_beams[i].shock->flags & SHOCK_FLAG_TRG_BLOCKER) // this is an enabled blocker and past boundary
            {
                for (int scount = i + 1; scount <= i + ar_beams[i].shock->trigger_cmdshort; scount++) // (cycle blockerbeamID +1) to (blockerbeamID + beams to lock)
                {
                    if (ar_beams[scount].shock && (ar_beams[scount].shock->flags & SHOCK_FLAG_ISTRIGGER)) // don't mess anything up if the user set the number too big
                    {
                        if (m_trigger_debug_enabled && !ar_beams[scount].shock->trigger_enabled && ar_beams[i].shock->last_debug_state != 1)
                        {
                            Log((" Trigger disabled. Blocker BeamID " + std::to_string(i) + " enabled trigger " + std::to_string(scount)).c_str());
                            ar_beams[i].shock->last_debug_state = 1;
                        }
                        ar_beams[scount].shock->trigger_enabled = false; // disable the trigger
                    }
                }
            }
            else if (ar_beams[i].shock->flags & SHOCK_FLAG_TRG_BLOCKER_A) // this is an enabled inverted blocker and inside boundary
            {
                for (int scount = i + 1; scount <= i + ar_beams[i].shock->trigger_cmdlong; scount++) // (cycle blockerbeamID + 1) to (blockerbeamID + beams to release)
                {
                    if (ar_beams[scount].shock && (ar_beams[scount].shock->flags & SHOCK_FLAG_ISTRIGGER)) // don't mess anything up if the user set the number too big
                    {
                        if (m_trigger_debug_enabled && ar_beams[scount].shock->trigger_enabled && ar_beams[i].shock->last_debug_state != 9)
                        {
                            Log((" Trigger enabled. Inverted Blocker BeamID " + std::to_string(i) + " disabled trigger " + std::to_string(scount)).c_str());
                            ar_beams[i].shock->last_debug_state = 9;
                        }
                        ar_beams[scount].shock->trigger_enabled = true; // enable the triggers
                    }
                }
            }
            else if (ar_beams[i].shock->flags & SHOCK_FLAG_TRG_CMD_BLOCKER) // this an enabled cmd-key-blocker and past a boundary
            {
                ar_command_key[ar_beams[i].shock->trigger_cmdshort].trigger_cmdkeyblock_state = false; // Release the cmdKey
                if (m_trigger_debug_enabled && ar_beams[i].shock->last_debug_state != 2)
                {
                    Log((" F-key trigger block released. Blocker BeamID " + std::to_string(i) + " Released F" + std::to_string(ar_beams[i].shock->trigger_cmdshort)).c_str());
                    ar_beams[i].shock->last_debug_state = 2;
                }
            }
            else if (ar_beams[i].shock->flags & SHOCK_FLAG_TRG_CMD_SWITCH) // this is an enabled cmdkey switch and past a boundary
            {
                if (!ar_beams[i].shock->trigger_switch_state)// this switch is triggered first time in this boundary
                {
                    for (int scount = 0; scount < ar_num_shocks; scount++)
                    {
                        int short1 = ar_beams[ar_shocks[scount].beamid].shock->trigger_cmdshort; // cmdshort of checked trigger beam
                        int short2 = ar_beams[i].shock->trigger_cmdshort; // cmdshort of switch beam
                        int long1 = ar_beams[ar_shocks[scount].beamid].shock->trigger_cmdlong; // cmdlong of checked trigger beam
                        int long2 = ar_beams[i].shock->trigger_cmdlong; // cmdlong of switch beam
                        int tmpi = ar_beams[ar_shocks[scount].beamid].shock->beamid; // beamID global of checked trigger beam
                        if (((short1 == short2 && long1 == long2) || (short1 == long2 && long1 == short2)) && i != tmpi) // found both command triggers then swap if its not the switching trigger
                        {
                            int tmpcmdkey = ar_beams[ar_shocks[scount].beamid].shock->trigger_cmdlong;
                            ar_beams[ar_shocks[scount].beamid].shock->trigger_cmdlong = ar_beams[ar_shocks[scount].beamid].shock->trigger_cmdshort;
                            ar_beams[ar_shocks[scount].beamid].shock->trigger_cmdshort = tmpcmdkey;
                            ar_beams[i].shock->trigger_switch_state = ar_beams[i].shock->trigger_boundary_t; //prevent trigger switching again before leaving boundaries or timeout
                            if (m_trigger_debug_enabled && ar_beams[i].shock->last_debug_state != 3)
                            {
                                Log((" Trigger F-key commands switched. Switch BeamID " + std::to_string(i)+ " switched commands of Trigger BeamID " + std::to_string(ar_beams[ar_shocks[scount].beamid].shock->beamid) + " to cmdShort: F" + std::to_string(ar_beams[ar_shocks[scount].beamid].shock->trigger_cmdshort) + ", cmdlong: F" + std::to_string(ar_beams[ar_shocks[scount].beamid].shock->trigger_cmdlong)).c_str());
                                ar_beams[i].shock->last_debug_state = 3;
                            }
                        }
                    }
                }
            }
            else
            { // just a trigger, check high/low boundary and set action
                if (difftoBeamL > ar_beams[i].longbound * ar_beams[i].L) // trigger past longbound
                {
                    if (ar_beams[i].shock->flags & SHOCK_FLAG_TRG_HOOK_UNLOCK)
                    {
                        if (trigger_hooks)
                        {
                            //autolock hooktoggle unlock
                            //hookToggle(ar_beams[i].shock->trigger_cmdlong, HOOK_UNLOCK, NODENUM_INVALID);
                            ActorLinkingRequest* rq = new ActorLinkingRequest();
                            rq->alr_type = ActorLinkingRequestType::HOOK_UNLOCK;
                            rq->alr_actor_instance_id = ar_instance_id;
                            rq->alr_hook_group = ar_beams[i].shock->trigger_cmdlong;
                            RequestActorLinking(rq);
                        }
                    }
                    else if (ar_beams[i].shock->flags & SHOCK_FLAG_TRG_HOOK_LOCK)
                    {
                        if (trigger_hooks)
                        {
                            //autolock hooktoggle lock
                            //hookToggle(ar_beams[i].shock->trigger_cmdlong, HOOK_LOCK, NODENUM_INVALID);
                            ActorLinkingRequest* rq = new ActorLinkingRequest();
                            rq->alr_type = ActorLinkingRequestType::HOOK_LOCK;
                            rq->alr_actor_instance_id = ar_instance_id;
                            rq->alr_hook_group = ar_beams[i].shock->trigger_cmdlong;
                            RequestActorLinking(rq);
                        }
                    }
                    else if (ar_beams[i].shock->flags & SHOCK_FLAG_TRG_ENGINE)
                    {
                        engineTriggerHelper(ar_beams[i].shock->trigger_cmdshort, EngineTriggerType(ar_beams[i].shock->trigger_cmdlong), 1.0f);
                    }
                    else
                    {
                        //just a trigger
                        if (!ar_command_key[ar_beams[i].shock->trigger_cmdlong].trigger_cmdkeyblock_state) // related cmdkey is not blocked
                        {
                            if (ar_beams[i].shock->flags & SHOCK_FLAG_TRG_CONTINUOUS)
                                ar_command_key[ar_beams[i].shock->trigger_cmdshort].triggerInputValue = 1; // continuous trigger only operates on trigger_cmdshort
                            else
                                ar_command_key[ar_beams[i].shock->trigger_cmdlong].triggerInputValue = 1;
                            if (m_trigger_debug_enabled && ar_beams[i].shock->last_debug_state != 4)
                            {
                                Log((" Trigger Longbound activated. Trigger BeamID " + std::to_string(i) + " Triggered F" + std::to_string(ar_beams[i].shock->trigger_cmdlong)).c_str());
                                ar_beams[i].shock->last_debug_state = 4;
                            }
                        }
                    }
                }
                else // trigger past short bound
                {
                    if (ar_beams[i].shock->flags & SHOCK_FLAG_TRG_HOOK_UNLOCK)
                    {
                        if (trigger_hooks)
                        {
                            //autolock hooktoggle unlock
                            //hookToggle(ar_beams[i].shock->trigger_cmdshort, HOOK_UNLOCK, NODENUM_INVALID);
                            ActorLinkingRequest* rq = new ActorLinkingRequest();
                            rq->alr_type = ActorLinkingRequestType::HOOK_UNLOCK;
                            rq->alr_actor_instance_id = ar_instance_id;
                            rq->alr_hook_group = ar_beams[i].shock->trigger_cmdshort;
                            RequestActorLinking(rq);
                        }
                    }
                    else if (ar_beams[i].shock->flags & SHOCK_FLAG_TRG_HOOK_LOCK)
                    {
                        if (trigger_hooks)
                        {
                            //autolock hooktoggle lock
                            //hookToggle(ar_beams[i].shock->trigger_cmdshort, HOOK_LOCK, NODENUM_INVALID);
                            ActorLinkingRequest* rq = new ActorLinkingRequest();
                            rq->alr_type = ActorLinkingRequestType::HOOK_LOCK;
                            rq->alr_actor_instance_id = ar_instance_id;
                            rq->alr_hook_group = ar_beams[i].shock->trigger_cmdshort;
                            RequestActorLinking(rq);
                        }
                    }
                    else if (ar_beams[i].shock->flags & SHOCK_FLAG_TRG_ENGINE)
                    {
                        bool triggerValue = !(ar_beams[i].shock->flags & SHOCK_FLAG_TRG_CONTINUOUS); // 0 if trigger is continuous, 1 otherwise

                        engineTriggerHelper(ar_beams[i].shock->trigger_cmdshort, EngineTriggerType(ar_beams[i].shock->trigger_cmdlong), triggerValue);
                    }
                    else
                    {
                        //just a trigger
                        if (!ar_command_key[ar_beams[i].shock->trigger_cmdshort].trigger_cmdkeyblock_state) // related cmdkey is not blocked
                        {
                            if (ar_beams[i].shock->flags & SHOCK_FLAG_TRG_CONTINUOUS)
                                ar_command_key[ar_beams[i].shock->trigger_cmdshort].triggerInputValue = 0; // continuous trigger only operates on trigger_cmdshort
                            else
                                ar_command_key[ar_beams[i].shock->trigger_cmdshort].triggerInputValue = 1;

                            if (m_trigger_debug_enabled && ar_beams[i].shock->last_debug_state != 5)
                            {
                                Log((" Trigger Shortbound activated. Trigger BeamID " + std::to_string(i) + " Triggered F" + std::to_string(ar_beams[i].shock->trigger_cmdshort)).c_str());
                                ar_beams[i].shock->last_debug_state = 5;
                            }
                        }
                    }
                }
            }
        }
        else // this is a trigger inside boundaries and its enabled
        {
            if (ar_beams[i].shock->flags & SHOCK_FLAG_TRG_CONTINUOUS) // this is an enabled continuous trigger
            {
                if (ar_beams[i].longbound - ar_beams[i].shortbound > 0.0f)
                {
                    float diffPercentage = difftoBeamL / ar_beams[i].L;
                    float triggerValue = (diffPercentage - ar_beams[i].shortbound) / (ar_beams[i].longbound - ar_beams[i].shortbound);

                    triggerValue = std::max(0.0f, triggerValue);
                    triggerValue = std::min(triggerValue, 1.0f);

                    if (ar_beams[i].shock->flags & SHOCK_FLAG_TRG_ENGINE) // this trigger controls an engine
                    {
                        engineTriggerHelper(ar_beams[i].shock->trigger_cmdshort, EngineTriggerType(ar_beams[i].shock->trigger_cmdlong), triggerValue);
                    }
                    else
                    {
                        // normal trigger
                        ar_command_key[ar_beams[i].shock->trigger_cmdshort].triggerInputValue = triggerValue;
                        ar_command_key[ar_beams[i].shock->trigger_cmdlong].triggerInputValue = triggerValue;
                    }
                }
            }
            else if (ar_beams[i].shock->flags & SHOCK_FLAG_TRG_BLOCKER) // this is an enabled blocker and inside boundary
            {
                for (int scount = i + 1; scount <= i + ar_beams[i].shock->trigger_cmdlong; scount++) // (cycle blockerbeamID + 1) to (blockerbeamID + beams to release)
                {
                    if (ar_beams[scount].shock && (ar_beams[scount].shock->flags & SHOCK_FLAG_ISTRIGGER)) // don't mess anything up if the user set the number too big
                    {
                        if (m_trigger_debug_enabled && ar_beams[scount].shock->trigger_enabled && ar_beams[i].shock->last_debug_state != 6)
                        {
                            Log((" Trigger enabled. Blocker BeamID " + std::to_string(i) + " disabled trigger " + std::to_string(scount)).c_str());
                            ar_beams[i].shock->last_debug_state = 6;
                        }
                        ar_beams[scount].shock->trigger_enabled = true; // enable the triggers
                    }
                }
            }
            else if (ar_beams[i].shock->flags & SHOCK_FLAG_TRG_BLOCKER_A) // this is an enabled reverse blocker and past boundary
            {
                for (int scount = i + 1; scount <= i + ar_beams[i].shock->trigger_cmdshort; scount++) // (cylce blockerbeamID +1) to (blockerbeamID + beams tob lock)
                {
                    if (ar_beams[scount].shock && (ar_beams[scount].shock->flags & SHOCK_FLAG_ISTRIGGER)) // dont mess anything up if the user set the number too big
                    {
                        if (m_trigger_debug_enabled && !ar_beams[scount].shock->trigger_enabled && ar_beams[i].shock->last_debug_state != 10)
                        {
                            Log((" Trigger disabled. Inverted Blocker BeamID " + std::to_string(i) + " enabled trigger " + std::to_string(scount)).c_str());
                            ar_beams[i].shock->last_debug_state = 10;
                        }
                        ar_beams[scount].shock->trigger_enabled = false; // disable the trigger
                    }
                }
            }
            else if ((ar_beams[i].shock->flags & SHOCK_FLAG_TRG_CMD_SWITCH) && ar_beams[i].shock->trigger_switch_state) // this is a switch that was activated and is back inside boundaries again
            {
                ar_beams[i].shock->trigger_switch_state = 0.0f; //trigger_switch reset
                if (m_trigger_debug_enabled && ar_beams[i].shock->last_debug_state != 7)
                {
                    Log((" Trigger switch reset. Switch BeamID " + std::to_string(i)).c_str());
                    ar_beams[i].shock->last_debug_state = 7;
                }
            }
            else if ((ar_beams[i].shock->flags & SHOCK_FLAG_TRG_CMD_BLOCKER) && !ar_command_key[ar_beams[i].shock->trigger_cmdshort].trigger_cmdkeyblock_state) // this cmdkeyblocker is inside boundaries and cmdkeystate is diabled
            {
                ar_command_key[ar_beams[i].shock->trigger_cmdshort].trigger_cmdkeyblock_state = true; // activate trigger blocking
                if (m_trigger_debug_enabled && ar_beams[i].shock->last_debug_state != 8)
                {
                    Log((" F-key trigger blocked. Blocker BeamID " + std::to_string(i) + " Blocked F" + std::to_string(ar_beams[i].shock->trigger_cmdshort)).c_str());
                    ar_beams[i].shock->last_debug_state = 8;
                }
            }
        }
    }
}

void Actor::engineTriggerHelper(int engineNumber, EngineTriggerType type, float triggerValue)
{
    // engineNumber = placeholder: actors do not have multiple engines yet

    switch (type)
    {
    case TRG_ENGINE_CLUTCH:
        if (ar_engine)
            ar_engine->setClutch(triggerValue);
        break;
    case TRG_ENGINE_BRAKE:
        ar_brake = triggerValue;
        break;
    case TRG_ENGINE_ACC:
        if (ar_engine)
            ar_engine->setAcc(triggerValue);
        break;
    case TRG_ENGINE_RPM:
        // TODO: Implement setTargetRPM in the Engine.cpp
        break;
    case TRG_ENGINE_SHIFTUP:
        if (ar_engine)
            ar_engine->shift(1);
        break;
    case TRG_ENGINE_SHIFTDOWN:
        if (ar_engine)
            ar_engine->shift(-1);
        break;
    default:
        break;
    }
}

// ===========================================================================
// Members relocated from Actor.cpp (V-71): construction and destruction.
// The constructor is a pure initializer list with zero application tokens;
// it lives here so the standalone harness can construct real Actors. The
// destructor rides along because constructing an Actor emits the vtable,
// which references it.
// ===========================================================================

Actor::Actor(
    ActorInstanceID_t actor_id,
    unsigned int vector_index,
    RigDef::DocumentPtr def,
    RoR::ActorSpawnRequest rq,
    ActorManager* actor_manager
)
    // Special values
    : m_actor_manager(actor_manager)
    , ar_nb_optimum(7, std::numeric_limits<float>::max())
    , ar_nb_reference(7, std::numeric_limits<float>::max())
    , m_tyre_pressure(this)
    , ar_nb_beams_scale(std::make_pair(1.0f, 1.0f))
    , ar_nb_shocks_scale(std::make_pair(1.0f, 1.0f))
    , ar_nb_wheels_scale(std::make_pair(1.0f, 1.0f))
    , ar_nb_beams_k_interval(std::make_pair(0.1f, 2.0f))
    , ar_nb_beams_d_interval(std::make_pair(0.1f, 2.0f))
    , ar_nb_shocks_k_interval(std::make_pair(0.1f, 8.0f))
    , ar_nb_shocks_d_interval(std::make_pair(0.1f, 8.0f))
    , ar_nb_wheels_k_interval(std::make_pair(1.0f, 1.0f))
    , ar_nb_wheels_d_interval(std::make_pair(1.0f, 1.0f))

    // Constructor parameters
    , m_avg_node_position_prev(rq.asr_position)
    , m_preloaded_with_terrain(rq.asr_origin == RoR::ActorSpawnRequest::Origin::TERRN_DEF)
    , m_avg_node_position(rq.asr_position)
    , ar_instance_id(actor_id)
    , ar_vector_index(vector_index)
    , m_avg_proped_wheel_radius(0.2f)
    , ar_filename(rq.asr_cache_entry->fname)
    , m_section_config(rq.asr_config)
    , m_used_actor_entry(rq.asr_cache_entry)
    , m_used_skin_entry(rq.asr_skin_entry)
    , m_working_tuneup_def(rq.asr_working_tuneup)

    // Public bit flags
    , ar_update_physics(false)
    , ar_disable_aerodyn_turbulent_drag(false)
    , ar_engine_hydraulics_ready(true) // !!
    , ar_guisettings_use_engine_max_rpm(false)
    , ar_hydro_speed_coupling_active(false)
    , ar_hydro_speed_coupling_enabled(false)
    , ar_arcade_controls(false)
    , ar_collision_relevant(false)
    , ar_is_police(false)
    , ar_rescuer_flag(false)
    , ar_forward_commands(false)
    , ar_import_commands(false)
    , ar_toggle_ropes(false)
    , ar_toggle_ties(false)

    // Private bit flags
    , m_hud_features_ok(false)
    , m_slidenodes_locked(false)
    , m_net_initialized(false)
    , m_water_contact(false)
    , m_water_contact_old(false)
    , m_has_command_beams(false)
    , ar_cparticles_active(false)
    , m_beam_break_debug_enabled(false)
    , m_beam_deform_debug_enabled(false)
    , m_trigger_debug_enabled(false)
    , m_disable_default_sounds(false)
    , m_disable_smoke(false)
{
}

Actor::~Actor()
{
    // This class must be handled by `ActorManager::DeleteActorInternal()` (use MSG_SIM_DELETE_ACTOR_REQUESTED) which performs disposal.
    assert(ar_state == ActorState::DISPOSED); // ROR_ASSERT expands to plain assert; spelled directly because this TU cannot include the application umbrella header
    // We don't dispose here as it's a complex process and not safe to do from a destructor, especially not at unpredictable time.
}

void Actor::DisposePhysicsResources()
{
    assert(ar_state != ActorState::DISPOSED);

    if (m_intra_point_col_detector)
    {
        delete m_intra_point_col_detector;
        m_intra_point_col_detector = nullptr;
    }

    if (m_inter_point_col_detector)
    {
        delete m_inter_point_col_detector;
        m_inter_point_col_detector = nullptr;
    }

    if (m_transfer_case)
        delete m_transfer_case;

    for (int i = 0; i < m_num_axle_diffs; ++i)
    {
        if (m_axle_diffs[i] != nullptr)
            delete m_axle_diffs[i];
    }
    m_num_axle_diffs = 0;

    for (int i = 0; i < m_num_wheel_diffs; ++i)
    {
        if (m_wheel_diffs[i] != nullptr)
            delete m_wheel_diffs[i];
    }
    m_num_wheel_diffs = 0;

    delete[] ar_nodes;
    ar_num_nodes = 0;
    m_wheel_node_count = 0;
    delete[] ar_beams;
    ar_num_beams = 0;
    delete[] ar_shocks;
    ar_num_shocks = 0;
    delete[] ar_rotators;
    ar_num_rotators = 0;
    delete[] ar_wings;
    ar_num_wings = 0;

    ar_state = ActorState::DISPOSED;
}
