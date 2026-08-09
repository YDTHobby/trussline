/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "trussline_solver.h"
#include "CmdKeyInertia.h"
#include "Vec3.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <vector>

namespace
{

static_assert(sizeof(tl_vec3) == sizeof(float) * 3, "tl_vec3 ABI must remain three floats");
static_assert(sizeof(RoR::Vec3) == sizeof(tl_vec3), "internal and C vectors must remain layout-compatible");

static const uint32_t DEFAULT_MAX_ACTORS = 16;
static const uint32_t DEFAULT_MAX_NODES = 4096;
static const uint32_t DEFAULT_MAX_BEAMS = 16384;
// 0.1 f matches SimConstants.h ("minimum beam length is 10 centimeters"); the
// seed originally carried 0.00001f, which was a transcription error.
static const float MIN_BEAM_LENGTH = 0.1f;
static const float SUPPORT_BEAM_LIMIT_DEFAULT = 4.0f;
static const float DEFAULT_GRAVITY = -9.81f;

using RoR::Vec3;

static Vec3 fromC(tl_vec3 value)
{
    return Vec3(value.x, value.y, value.z);
}

static tl_vec3 toC(const Vec3& value)
{
    const tl_vec3 result = {value.x, value.y, value.z};
    return result;
}

struct Node
{
    Vec3 rel_position;
    Vec3 abs_position;
    Vec3 velocity;
    Vec3 forces;
    float mass;
    bool immovable;
    bool no_ground_contact;
    bool has_ground_contact;
    bool cab;
};

enum BeamBounded
{
    BOUNDED_NONE = 0,
    SHOCK1,
    TRIGGER,
    SHOCK2,
    SHOCK3,
    SUPPORTBEAM,
    ROPE
};

struct Beam
{
    uint32_t node_a;
    uint32_t node_b;
    float spring;
    float damping;
    float length;
    float minmaxposnegstress;
    float maxposstress;
    float maxnegstress;
    float strength;
    float stress;
    float plastic_coef;
    float shortbound;
    float longbound;
    float interp_spring;
    float interp_damp;
    int bounded;
    int type;
    int shock; /* index into Actor::shocks, -1 when none */
    bool disabled;
    bool broken;
    bool inter_actor;
};

struct Shock
{
    float springin, dampin, sprogin, dprogin;
    float springout, dampout, sprogout, dprogout;
    float splitin, dslowin, dfastin;
    float splitout, dslowout, dfastout;
    float sbd_spring, sbd_damp;
    bool softbump;
};

struct Hydro
{
    uint32_t beam_index;
    float ref_length;
    float speed;
    uint32_t flags;
    bool has_animators;
    /* Production physics-loop inertia state machine. Default-constructed it
     * has no curves, and the curve-less CalcCmdKeyDelay is a pure
     * pass-through - which matches vehicles that define no inertia. */
    RoR::CmdKeyInertia inertia;
};

struct Actor
{
    tl_actor_id id;
    Vec3 origin;
    std::vector<Node> nodes;
    std::vector<Beam> beams;
    std::vector<Shock> shocks;
    std::vector<Hydro> hydros;
    float hydro_dir_state;
    float hydro_dir_command;
    float hydro_aileron_state;
    float hydro_aileron_command;
    float hydro_rudder_state;
    float hydro_rudder_command;
    float hydro_elevator_state;
    float hydro_elevator_command;
    /* Mirrors ar_node_to_beam_connections; consulted by the breakage cab-node
     * guard (GetNumActiveConnectedBeams). */
    std::vector<std::vector<uint32_t> > node_beam_connections;
    float controls[TL_CTRL_COUNT];
    int gear;

    Actor()
        : id(TL_INVALID_ACTOR),
          hydro_dir_state(0.f), hydro_dir_command(0.f),
          hydro_aileron_state(0.f), hydro_aileron_command(0.f),
          hydro_rudder_state(0.f), hydro_rudder_command(0.f),
          hydro_elevator_state(0.f), hydro_elevator_command(0.f),
          gear(0)
    {
        std::memset(controls, 0, sizeof(controls));
    }
};

static float bitsToFloat(int32_t bits)
{
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

static int32_t floatToBits(float value)
{
    int32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static float fastInvSqrt(float value)
{
    const int32_t bits = 0x5f3759df - (floatToBits(value) >> 1);
    float result = bitsToFloat(bits);
    result *= 1.5f - (0.5f * value * result * result);
    return result;
}

static float approxSqrt(float value)
{
    const int32_t bits = ((floatToBits(value) - 1065353216) >> 1) + 1065353216;
    return bitsToFloat(bits);
}

static bool isFinite(float value)
{
    return std::isfinite(value) != 0;
}

static void setResult(tl_result* out, tl_result value)
{
    if (out != NULL)
        *out = value;
}

} // namespace

struct tl_world
{
    tl_host_callbacks host;
    uint32_t max_actors;
    uint32_t max_nodes;
    uint32_t max_beams;
    bool deterministic;
    tl_actor_id next_actor_id;
    double remainder_seconds;
    double last_step_ms;
    double total_step_ms;
    uint64_t timed_step_calls;
    std::vector<std::unique_ptr<Actor> > actors;

    tl_world()
        : max_actors(DEFAULT_MAX_ACTORS), max_nodes(DEFAULT_MAX_NODES),
          max_beams(DEFAULT_MAX_BEAMS), deterministic(false), next_actor_id(1),
          remainder_seconds(0.0), last_step_ms(0.0), total_step_ms(0.0),
          timed_step_calls(0)
    {
        std::memset(&host, 0, sizeof(host));
    }
};

namespace
{

static Actor* findActor(tl_world* world, tl_actor_id id)
{
    if (world == NULL || id == TL_INVALID_ACTOR)
        return NULL;
    for (size_t i = 0; i < world->actors.size(); ++i)
        if (world->actors[i] != NULL && world->actors[i]->id == id)
            return world->actors[i].get();
    return NULL;
}

static const Actor* findActor(const tl_world* world, tl_actor_id id)
{
    return findActor(const_cast<tl_world*>(world), id);
}

static Vec3 worldGravity(const tl_world& world)
{
    if (world.host.gravity != NULL)
        return fromC(world.host.gravity(world.host.user));
    return Vec3(0.f, DEFAULT_GRAVITY, 0.f);
}

static float groundHeight(const tl_world& world, float x, float z)
{
    if (world.host.ground_height != NULL)
        return world.host.ground_height(world.host.user, x, z);
    return 0.f;
}

// Counts live unbounded beams on a node - transcription of
// Actor::GetNumActiveConnectedBeams (Actor.cpp), used by the breakage guard.
static int numActiveConnectedBeams(const Actor& actor, uint32_t node_index)
{
    int total_live_beams = 0;
    const std::vector<uint32_t>& connections = actor.node_beam_connections[node_index];
    for (size_t i = 0; i < connections.size(); ++i)
    {
        const Beam& beam = actor.beams[connections[i]];
        if (!beam.disabled && beam.bounded == BOUNDED_NONE)
            ++total_live_beams;
    }
    return total_live_beams;
}

// Transcription of Actor::CalcShocks2 (Actor.cpp). Pure function of static
// shock parameters, the current length delta and closure velocity.
static void calcShocks2(const Beam& beam, const Shock& shock, float length_delta,
                        float& spring, float& damping, float velocity)
{
    if (velocity > 0) // Extension
    {
        spring = shock.springout;
        damping = shock.dampout;
        // add progression
        float logafactor = 1.0f;
        if (beam.longbound != 0.0f)
        {
            logafactor = length_delta / (beam.longbound * beam.length);
            logafactor = std::min(logafactor * logafactor, 1.0f);
        }
        spring += shock.sprogout * spring * logafactor;
        damping += shock.dprogout * damping * logafactor;
    }
    else // Compression
    {
        spring = shock.springin;
        damping = shock.dampin;
        // add progression
        float logafactor = 1.0f;
        if (beam.shortbound != 0.0f)
        {
            logafactor = length_delta / (beam.shortbound * beam.length);
            logafactor = std::min(logafactor * logafactor, 1.0f);
        }
        spring += shock.sprogin * spring * logafactor;
        damping += shock.dprogin * damping * logafactor;
    }
    if (shock.softbump)
    {
        // soft bump shocks
        const float beamsLep = beam.length * 0.8f;
        const float longboundprelimit = beam.longbound * beamsLep;
        const float shortboundprelimit = -beam.shortbound * beamsLep;
        if (length_delta > longboundprelimit)
        {
            // reset to longbound progressive values (oscillating beam workaround)
            spring = shock.springout;
            damping = shock.dampout;
            // add progression
            float logafactor = 1.0f;
            if (beam.longbound != 0.0f)
            {
                logafactor = length_delta / (beam.longbound * beam.length);
                logafactor = std::min(logafactor * logafactor, 1.0f);
            }
            spring += shock.sprogout * spring * logafactor;
            damping += shock.dprogout * damping * logafactor;
            // add shortbump progression
            logafactor = 1.0f;
            if (beam.longbound != 0.0f)
            {
                logafactor = ((length_delta - longboundprelimit) * 5.0f) / (beam.longbound * beam.length);
                logafactor = std::min(logafactor * logafactor, 1.0f);
            }
            spring += (spring + 100.0f) * shock.sprogout * logafactor;
            damping += (damping + 100.0f) * shock.dprogout * logafactor;
            if (velocity < 0)
            {
                // rebound mode..get new values
                spring = shock.springin;
                damping = shock.dampin;
            }
        }
        else if (length_delta < shortboundprelimit)
        {
            // reset to shortbound progressive values (oscillating beam workaround)
            spring = shock.springin;
            damping = shock.dampin;
            // add progression
            float logafactor = 1.0f;
            if (beam.shortbound != 0.0f)
            {
                logafactor = length_delta / (beam.shortbound * beam.length);
                logafactor = std::min(logafactor * logafactor, 1.0f);
            }
            spring += shock.sprogin * spring * logafactor;
            damping += shock.dprogin * damping * logafactor;
            // add shortbump progression
            logafactor = 1.0f;
            if (beam.shortbound != 0.0f)
            {
                logafactor = ((length_delta - shortboundprelimit) * 5.0f) / (beam.shortbound * beam.length);
                logafactor = std::min(logafactor * logafactor, 1.0f);
            }
            spring += (spring + 100.0f) * shock.sprogout * logafactor;
            damping += (damping + 100.0f) * shock.dprogout * logafactor;
            if (velocity > 0)
            {
                // rebound mode..get new values
                spring = shock.springout;
                damping = shock.dampout;
            }
        }
        if (length_delta > beam.longbound * beam.length || length_delta < -beam.shortbound * beam.length)
        {
            // block reached...hard bump in soft mode with 4x default damping
            spring = std::max(spring, shock.sbd_spring);
            damping = std::max(damping, shock.sbd_damp);
        }
    }
    else if (length_delta > beam.longbound * beam.length || length_delta < -beam.shortbound * beam.length)
    {
        // hard (normal) shock bump
        spring = shock.sbd_spring;
        damping = shock.sbd_damp;
    }
}

// Transcription of Actor::CalcShocks3 (Actor.cpp). The clamp keeps OGRE
// Math::Clamp's audited max(min(value, max), min) order.
static void calcShocks3(const Beam& beam, const Shock& shock, float length_delta,
                        float& spring, float& damping, float velocity)
{
    if (length_delta > beam.longbound * beam.length)
    {
        const float interp_ratio = length_delta - beam.longbound * beam.length;
        spring += (shock.sbd_spring - spring) * interp_ratio;
        damping += (shock.sbd_damp - damping) * interp_ratio;
    }
    else if (length_delta < -beam.shortbound * beam.length)
    {
        const float interp_ratio = -length_delta - beam.shortbound * beam.length;
        spring += (shock.sbd_spring - spring) * interp_ratio;
        damping += (shock.sbd_damp - damping) * interp_ratio;
    }
    else if (velocity > 0) // Extension
    {
        velocity = std::max(std::min(std::abs(velocity), 20.0f), 0.15f);
        spring = shock.springout;
        damping = shock.dampout * shock.dslowout * std::min(velocity, shock.splitout) +
                  shock.dampout * shock.dfastout * std::max(0.0f, velocity - shock.splitout);
        damping /= velocity;
    }
    else if (velocity < 0) // Compression
    {
        velocity = std::max(std::min(std::abs(velocity), 20.0f), 0.15f);
        spring = shock.springin;
        damping = shock.dampin * shock.dslowin * std::min(velocity, shock.splitin) +
                  shock.dampin * shock.dfastin * std::max(0.0f, velocity - shock.splitin);
        damping /= velocity;
    }
}

// Transcription of Actor::CalcBeams (ActorForcesEuler.cpp). Deliberate
// exclusions, each falling back to plain spring/damper behavior or a no-op:
// TRIGGER command injection (its force path is already plain spring/damper in
// the reference), detacher groups and wheel detachers (no wheels),
// buoyant-hull sinking, sound and debug logging. SHOCK2/SHOCK3 beams without
// an exported shock record also fall back to plain behavior.
static void calcBeams(Actor& actor)
{
    for (size_t i = 0; i < actor.beams.size(); ++i)
    {
        Beam& beam = actor.beams[i];
        if (beam.disabled || beam.inter_actor)
            continue;

        Node& node_a = actor.nodes[beam.node_a];
        Node& node_b = actor.nodes[beam.node_b];
        Vec3 displacement = node_a.rel_position - node_b.rel_position;
        float distance = displacement.squaredLength();
        if (distance <= std::numeric_limits<float>::min())
            continue;

        const float inverse_distance = fastInvSqrt(distance);
        distance *= inverse_distance;
        const float length_delta = distance - beam.length;
        float spring = beam.spring;
        float damping = beam.damping;
        const float velocity = (node_a.velocity - node_b.velocity).dotProduct(displacement) * inverse_distance;

        if (beam.bounded == SHOCK1)
        {
            float interp_ratio = 0.f;
            if (length_delta > beam.longbound * beam.length)
                interp_ratio = length_delta - beam.longbound * beam.length;
            else if (length_delta < -beam.shortbound * beam.length)
                interp_ratio = -length_delta - beam.shortbound * beam.length;

            if (interp_ratio != 0.f)
            {
                spring += (beam.interp_spring - spring) * interp_ratio;
                damping += (beam.interp_damp - damping) * interp_ratio;
            }
        }
        else if (beam.bounded == SHOCK2 && beam.shock >= 0)
        {
            calcShocks2(beam, actor.shocks[beam.shock], length_delta, spring, damping, velocity);
        }
        else if (beam.bounded == SHOCK3 && beam.shock >= 0)
        {
            calcShocks3(beam, actor.shocks[beam.shock], length_delta, spring, damping, velocity);
        }
        else if (beam.bounded == SUPPORTBEAM)
        {
            if (length_delta > 0.f)
            {
                spring = 0.f;
                damping *= 0.1f;
                float break_limit = SUPPORT_BEAM_LIMIT_DEFAULT;
                if (beam.longbound > 0.f)
                    break_limit = beam.longbound;
                if (length_delta > beam.length * break_limit)
                {
                    beam.broken = true;
                    beam.disabled = true;
                }
            }
        }
        else if (beam.bounded == ROPE && length_delta < 0.f)
        {
            spring = 0.f;
            damping *= 0.1f;
        }

        float stress = -spring * length_delta - damping * velocity;
        beam.stress = stress;

        float absolute_stress = std::abs(stress);
        if (absolute_stress > beam.minmaxposnegstress)
        {
            if (beam.type == 0 && beam.bounded != SHOCK1 && spring != 0.f)
            {
                if (stress > beam.maxposstress && length_delta < 0.f) // compression
                {
                    const float yield_length = beam.maxposstress / spring;
                    const float deform = length_delta + yield_length * (1.f - beam.plastic_coef);
                    const float old_length = beam.length;
                    beam.length = std::max(MIN_BEAM_LENGTH, beam.length + deform);
                    stress -= (stress - beam.maxposstress) * 0.5f;
                    absolute_stress = stress;
                    if (old_length > beam.length)
                    {
                        beam.maxposstress *= old_length / beam.length;
                        beam.minmaxposnegstress = std::min(beam.maxposstress, -beam.maxnegstress);
                        beam.minmaxposnegstress = std::min(beam.minmaxposnegstress, beam.strength);
                    }
                }
                else if (stress < beam.maxnegstress && length_delta > 0.f) // expansion
                {
                    const float yield_length = beam.maxnegstress / spring;
                    const float deform = length_delta + yield_length * (1.f - beam.plastic_coef);
                    const float old_length = beam.length;
                    beam.length += deform;
                    stress -= (stress - beam.maxnegstress) * 0.5f;
                    absolute_stress = -stress;
                    if (old_length > 0.f && beam.length > old_length)
                    {
                        beam.maxnegstress *= beam.length / old_length;
                        beam.minmaxposnegstress = std::min(beam.maxposstress, -beam.maxnegstress);
                        beam.minmaxposnegstress = std::min(beam.minmaxposnegstress, beam.strength);
                    }
                    beam.strength -= deform * spring;
                }
            }

            if (absolute_stress > beam.strength)
            {
                // Break only when neither endpoint is a collision-triangle node
                // hanging on its last two live beams.
                if (!((node_a.cab && numActiveConnectedBeams(actor, beam.node_a) < 3) ||
                      (node_b.cab && numActiveConnectedBeams(actor, beam.node_b) < 3)))
                {
                    stress = 0.f;
                    beam.broken = true;
                    beam.disabled = true;
                }
                else
                {
                    beam.strength = 2.f * beam.minmaxposnegstress;
                }
            }
        }

        Vec3 force = displacement;
        force *= stress * inverse_distance;
        node_a.forces += force;
        node_b.forces -= force;
    }
}

static void calcNodes(const tl_world& world, Actor& actor, const Vec3& gravity)
{
    for (size_t i = 0; i < actor.nodes.size(); ++i)
    {
        Node& node = actor.nodes[i];
        if (!node.no_ground_contact)
        {
            const float height = groundHeight(world, node.abs_position.x, node.abs_position.z);
            if (node.abs_position.y < height)
            {
                node.has_ground_contact = true;
                node.forces.y += (height - node.abs_position.y) * 100000.f - node.velocity.y * 1000.f;
            }
            else
            {
                node.has_ground_contact = false;
            }
        }

        if (!node.immovable)
        {
            node.velocity += node.forces * (1.f / node.mass) * TL_PHYSICS_DT;
            node.rel_position += node.velocity * TL_PHYSICS_DT;
            node.abs_position = actor.origin + node.rel_position;
        }

        node.forces = gravity * node.mass;
        if (approxSqrt(node.velocity.squaredLength()) > 6860.f)
            node.velocity = Vec3();
    }
}

// Transcription of Actor::CalcHydros (ActorForcesEuler.cpp), with the
// following fixed inputs, each matching this harness's actual state:
// - wheel_speed is 0 (the kernel has no wheels), so the SPEED contribution
//   and the speed-coupled steering rate use exactly that;
// - the speed-coupling booleans stay false (their desktop values are runtime
//   input-source state, false at spawn), so steering takes the analog path;
// - analog smoothing/sensitivity use 1.0, the io_analog_* CVar defaults.
// Animator entries are skipped whole (aircraft/engine state does not exist
// here) and the display-only wheel angle is not tracked.
static void calcHydros(Actor& actor)
{
    const float wheel_speed = 0.f;

    //direction
    if (actor.hydro_dir_state != 0 || actor.hydro_dir_command != 0)
    {
        // need a maximum rate for analog devices, otherwise hydro beams break
        const float smoothing = 1.0f;
        const float sensitivity = 1.0f;
        const float diff = actor.hydro_dir_command - actor.hydro_dir_state;
        const float rate = std::exp(-std::min(std::abs(diff), 1.0f) / sensitivity) * diff;
        actor.hydro_dir_state += (10.0f / smoothing) * TL_PHYSICS_DT * rate;
    }
    //aileron
    if (actor.hydro_aileron_state != 0 || actor.hydro_aileron_command != 0)
    {
        if (actor.hydro_aileron_command != 0)
        {
            if (actor.hydro_aileron_state > actor.hydro_aileron_command)
                actor.hydro_aileron_state -= TL_PHYSICS_DT * 4.0;
            else
                actor.hydro_aileron_state += TL_PHYSICS_DT * 4.0;
        }
        const float delta = TL_PHYSICS_DT;
        if (actor.hydro_aileron_state > delta)
            actor.hydro_aileron_state -= delta;
        else if (actor.hydro_aileron_state < -delta)
            actor.hydro_aileron_state += delta;
        else
            actor.hydro_aileron_state = 0;
    }
    //rudder
    if (actor.hydro_rudder_state != 0 || actor.hydro_rudder_command != 0)
    {
        if (actor.hydro_rudder_command != 0)
        {
            if (actor.hydro_rudder_state > actor.hydro_rudder_command)
                actor.hydro_rudder_state -= TL_PHYSICS_DT * 4.0;
            else
                actor.hydro_rudder_state += TL_PHYSICS_DT * 4.0;
        }
        const float delta = TL_PHYSICS_DT;
        if (actor.hydro_rudder_state > delta)
            actor.hydro_rudder_state -= delta;
        else if (actor.hydro_rudder_state < -delta)
            actor.hydro_rudder_state += delta;
        else
            actor.hydro_rudder_state = 0;
    }
    //elevator
    if (actor.hydro_elevator_state != 0 || actor.hydro_elevator_command != 0)
    {
        if (actor.hydro_elevator_command != 0)
        {
            if (actor.hydro_elevator_state > actor.hydro_elevator_command)
                actor.hydro_elevator_state -= TL_PHYSICS_DT * 4.0;
            else
                actor.hydro_elevator_state += TL_PHYSICS_DT * 4.0;
        }
        const float delta = TL_PHYSICS_DT;
        if (actor.hydro_elevator_state > delta)
            actor.hydro_elevator_state -= delta;
        else if (actor.hydro_elevator_state < -delta)
            actor.hydro_elevator_state += delta;
        else
            actor.hydro_elevator_state = 0;
    }
    //update length, dirstate between -1.0 and 1.0
    for (size_t i = 0; i < actor.hydros.size(); ++i)
    {
        Hydro& hydro = actor.hydros[i];
        if (hydro.has_animators)
            continue;

        //compound hydro
        float cstate = 0.0f;
        int div = 0;
        if (hydro.flags & TL_HYDRO_SPEED)
        {
            //special treatment for SPEED
            if (wheel_speed < 12.0f)
                cstate += actor.hydro_dir_state * (12.0f - wheel_speed) / 12.0f;
            div++;
        }
        if (hydro.flags & TL_HYDRO_DIR)
        {
            cstate += actor.hydro_dir_state;
            div++;
        }
        if (hydro.flags & TL_HYDRO_AILERON)
        {
            cstate += actor.hydro_aileron_state;
            div++;
        }
        if (hydro.flags & TL_HYDRO_RUDDER)
        {
            cstate += actor.hydro_rudder_state;
            div++;
        }
        if (hydro.flags & TL_HYDRO_ELEVATOR)
        {
            cstate += actor.hydro_elevator_state;
            div++;
        }
        if (hydro.flags & TL_HYDRO_REV_AILERON)
        {
            cstate -= actor.hydro_aileron_state;
            div++;
        }
        if (hydro.flags & TL_HYDRO_REV_RUDDER)
        {
            cstate -= actor.hydro_rudder_state;
            div++;
        }
        if (hydro.flags & TL_HYDRO_REV_ELEVATOR)
        {
            cstate -= actor.hydro_elevator_state;
            div++;
        }

        if (cstate > 1.0)
            cstate = 1.0;
        if (cstate < -1.0)
            cstate = -1.0;

        // Final composition
        if (div)
        {
            cstate /= (float)div;

            cstate = hydro.inertia.CalcCmdKeyDelay(cstate, TL_PHYSICS_DT);

            const float factor = 1.0 - cstate * hydro.speed;
            actor.beams[hydro.beam_index].length = hydro.ref_length * factor;
        }
    }
}

static void runSubstep(tl_world& world)
{
    const Vec3 gravity = worldGravity(world);
    for (size_t i = 0; i < world.actors.size(); ++i)
    {
        if (world.actors[i] == NULL)
            continue;
        Actor& actor = *world.actors[i];
        // The steering control feeds the same command the desktop input layer
        // writes; sampled once per substep.
        actor.hydro_dir_command = actor.controls[TL_CTRL_STEER];
        calcHydros(actor);
        calcBeams(actor);
        calcNodes(world, actor, gravity);
    }
}

} // namespace

extern "C" tl_world* tl_world_create(const tl_world_desc* desc, tl_result* out_err)
{
    setResult(out_err, TL_OK);
#if defined(TL_SOLVER_FAST_MATH_BUILD)
    if (desc != NULL && desc->deterministic != 0)
    {
        setResult(out_err, TL_ERR_UNSUPPORTED);
        return NULL;
    }
#endif
    try
    {
        std::unique_ptr<tl_world> world(new tl_world());
        if (desc != NULL)
        {
            if (desc->host != NULL)
                world->host = *desc->host;
            world->max_actors = desc->max_actors != 0 ? desc->max_actors : DEFAULT_MAX_ACTORS;
            world->max_nodes = desc->max_nodes_per_actor != 0 ? desc->max_nodes_per_actor : DEFAULT_MAX_NODES;
            world->max_beams = desc->max_beams_per_actor != 0 ? desc->max_beams_per_actor : DEFAULT_MAX_BEAMS;
            world->deterministic = desc->deterministic != 0;
        }
        world->actors.reserve(world->max_actors);
        return world.release();
    }
    catch (const std::bad_alloc&)
    {
        setResult(out_err, TL_ERR_OUT_OF_MEMORY);
        return NULL;
    }
}

extern "C" void tl_world_destroy(tl_world* world)
{
    delete world;
}

extern "C" tl_actor_id tl_actor_spawn(tl_world* world, const tl_actor_desc* desc,
                                        tl_result* out_err)
{
    setResult(out_err, TL_ERR_INVALID_ARG);
    if (world == NULL || desc == NULL || desc->nodes == NULL || desc->beams == NULL ||
        desc->node_count == 0 || desc->beam_count == 0)
        return TL_INVALID_ACTOR;
    if (desc->node_count > world->max_nodes || desc->beam_count > world->max_beams)
    {
        setResult(out_err, TL_ERR_UNSUPPORTED);
        return TL_INVALID_ACTOR;
    }

    uint32_t active_count = 0;
    for (size_t i = 0; i < world->actors.size(); ++i)
        active_count += world->actors[i] != NULL ? 1u : 0u;
    if (active_count >= world->max_actors)
    {
        setResult(out_err, TL_ERR_ACTOR_LIMIT);
        return TL_INVALID_ACTOR;
    }

    for (size_t i = 0; i < desc->node_count; ++i)
    {
        const tl_node_desc& node = desc->nodes[i];
        if (!isFinite(node.position.x) || !isFinite(node.position.y) ||
            !isFinite(node.position.z) || !isFinite(node.mass) || node.mass <= 0.f)
        {
            setResult(out_err, TL_ERR_BAD_SCENE_DATA);
            return TL_INVALID_ACTOR;
        }
    }
    for (size_t i = 0; i < desc->beam_count; ++i)
    {
        const tl_beam_desc& beam = desc->beams[i];
        if (beam.node_a >= desc->node_count || beam.node_b >= desc->node_count ||
            beam.node_a == beam.node_b || !isFinite(beam.spring) ||
            !isFinite(beam.damping) || !isFinite(beam.length) || beam.length <= 0.f ||
            !isFinite(beam.shortbound) || !isFinite(beam.longbound) ||
            !isFinite(beam.maxposstress) || !isFinite(beam.maxnegstress) ||
            !isFinite(beam.minmaxposnegstress) || !isFinite(beam.strength) ||
            !isFinite(beam.plastic_coef) || !isFinite(beam.interp_spring) ||
            !isFinite(beam.interp_damp))
        {
            setResult(out_err, TL_ERR_BAD_SCENE_DATA);
            return TL_INVALID_ACTOR;
        }
    }
    if (desc->shock_count > 0 && desc->shocks == NULL)
    {
        setResult(out_err, TL_ERR_INVALID_ARG);
        return TL_INVALID_ACTOR;
    }
    if (desc->hydro_count > 0 && desc->hydros == NULL)
    {
        setResult(out_err, TL_ERR_INVALID_ARG);
        return TL_INVALID_ACTOR;
    }
    if (desc->wheel_count > 0)
    {
        setResult(out_err, desc->wheels == NULL ? TL_ERR_INVALID_ARG : TL_ERR_UNSUPPORTED);
        return TL_INVALID_ACTOR;
    }
    for (size_t i = 0; i < desc->hydro_count; ++i)
    {
        const tl_hydro_desc& hydro = desc->hydros[i];
        if (hydro.beam_index >= desc->beam_count ||
            !isFinite(hydro.ref_length) || hydro.ref_length <= 0.f ||
            !isFinite(hydro.speed) ||
            !isFinite(hydro.inertia_start_delay) || !isFinite(hydro.inertia_stop_delay))
        {
            setResult(out_err, TL_ERR_BAD_SCENE_DATA);
            return TL_INVALID_ACTOR;
        }
    }
    for (size_t i = 0; i < desc->shock_count; ++i)
    {
        const tl_shock_desc& shock = desc->shocks[i];
        if (shock.beam_index >= desc->beam_count ||
            !isFinite(shock.springin) || !isFinite(shock.dampin) ||
            !isFinite(shock.sprogin) || !isFinite(shock.dprogin) ||
            !isFinite(shock.springout) || !isFinite(shock.dampout) ||
            !isFinite(shock.sprogout) || !isFinite(shock.dprogout) ||
            !isFinite(shock.splitin) || !isFinite(shock.dslowin) ||
            !isFinite(shock.dfastin) || !isFinite(shock.splitout) ||
            !isFinite(shock.dslowout) || !isFinite(shock.dfastout) ||
            !isFinite(shock.sbd_spring) || !isFinite(shock.sbd_damp))
        {
            setResult(out_err, TL_ERR_BAD_SCENE_DATA);
            return TL_INVALID_ACTOR;
        }
    }

    try
    {
        std::unique_ptr<Actor> actor(new Actor());
        actor->id = world->next_actor_id++;
        if (actor->id == TL_INVALID_ACTOR)
            actor->id = world->next_actor_id++;
        actor->origin = fromC(desc->spawn_position);
        actor->nodes.resize(desc->node_count);
        actor->beams.resize(desc->beam_count);

        const float sine = std::sin(desc->spawn_rotation_y);
        const float cosine = std::cos(desc->spawn_rotation_y);
        const Vec3 gravity = worldGravity(*world);
        for (size_t i = 0; i < desc->node_count; ++i)
        {
            const tl_node_desc& source = desc->nodes[i];
            Node& target = actor->nodes[i];
            const Vec3 position = fromC(source.position);
            target.rel_position = Vec3(position.x * cosine - position.z * sine,
                                       position.y,
                                       position.x * sine + position.z * cosine);
            target.abs_position = actor->origin + target.rel_position;
            target.velocity = Vec3();
            target.mass = source.mass;
            target.forces = gravity * target.mass;
            target.immovable = (source.flags & TL_NODE_IMMOVABLE) != 0;
            target.no_ground_contact = (source.flags & TL_NODE_NO_GROUND_CONTACT) != 0;
            target.has_ground_contact = false;
            target.cab = (source.flags & TL_NODE_CAB) != 0;
        }
        actor->node_beam_connections.resize(desc->node_count);
        for (size_t i = 0; i < desc->beam_count; ++i)
        {
            const tl_beam_desc& source = desc->beams[i];
            Beam& target = actor->beams[i];
            target.node_a = source.node_a;
            target.node_b = source.node_b;
            target.spring = source.spring;
            target.damping = source.damping;
            target.length = source.length;
            // Zero-valued deformation fields select the seed's historical
            // defaults so synthetic scenes keep their pre-TLSCENE2 behavior.
            target.maxposstress = source.maxposstress > 0.f ? source.maxposstress : 100000.f;
            target.maxnegstress = source.maxnegstress < 0.f ? source.maxnegstress : -100000.f;
            target.strength = source.strength > 0.f ? source.strength : 100000.f;
            target.minmaxposnegstress =
                source.minmaxposnegstress > 0.f ? source.minmaxposnegstress : 100000.f;
            target.plastic_coef = source.plastic_coef > 0.f ? source.plastic_coef : 0.5f;
            target.shortbound = source.shortbound;
            target.longbound = source.longbound;
            target.interp_spring = source.interp_spring > 0.f ? source.interp_spring : 9000000.f;
            target.interp_damp = source.interp_damp > 0.f ? source.interp_damp : 12000.f;
            target.bounded = static_cast<int>(source.flags & 0xffu);
            target.type = static_cast<int>(source.beam_type);
            target.shock = -1;
            target.disabled = (source.flags & TL_BEAM_DISABLED) != 0;
            target.broken = false;
            target.inter_actor = false;
            target.stress = 0.f;
            actor->node_beam_connections[source.node_a].push_back(static_cast<uint32_t>(i));
            actor->node_beam_connections[source.node_b].push_back(static_cast<uint32_t>(i));
        }
        actor->shocks.resize(desc->shock_count);
        for (size_t i = 0; i < desc->shock_count; ++i)
        {
            const tl_shock_desc& source = desc->shocks[i];
            Shock& target = actor->shocks[i];
            target.springin = source.springin;
            target.dampin = source.dampin;
            target.sprogin = source.sprogin;
            target.dprogin = source.dprogin;
            target.springout = source.springout;
            target.dampout = source.dampout;
            target.sprogout = source.sprogout;
            target.dprogout = source.dprogout;
            target.splitin = source.splitin;
            target.dslowin = source.dslowin;
            target.dfastin = source.dfastin;
            target.splitout = source.splitout;
            target.dslowout = source.dslowout;
            target.dfastout = source.dfastout;
            target.sbd_spring = source.sbd_spring;
            target.sbd_damp = source.sbd_damp;
            target.softbump = (source.flags & TL_SHOCK_SOFTBUMP) != 0;
            actor->beams[source.beam_index].shock = static_cast<int>(i);
        }
        actor->hydros.resize(desc->hydro_count);
        for (size_t i = 0; i < desc->hydro_count; ++i)
        {
            const tl_hydro_desc& source = desc->hydros[i];
            Hydro& target = actor->hydros[i];
            target.beam_index = source.beam_index;
            target.ref_length = source.ref_length;
            target.speed = source.speed;
            target.flags = source.flags;
            target.has_animators = source.has_animators != 0;
            // target.inertia stays default-constructed: no curves, pure
            // pass-through, matching vehicles without inertia definitions.
        }

        const tl_actor_id id = actor->id;
        for (size_t i = 0; i < world->actors.size(); ++i)
        {
            if (world->actors[i] == NULL)
            {
                world->actors[i] = std::move(actor);
                setResult(out_err, TL_OK);
                return id;
            }
        }
        world->actors.push_back(std::move(actor));
        setResult(out_err, TL_OK);
        return id;
    }
    catch (const std::bad_alloc&)
    {
        setResult(out_err, TL_ERR_OUT_OF_MEMORY);
        return TL_INVALID_ACTOR;
    }
}

extern "C" tl_result tl_actor_remove(tl_world* world, tl_actor_id id)
{
    if (world == NULL || id == TL_INVALID_ACTOR)
        return TL_ERR_INVALID_ARG;
    for (size_t i = 0; i < world->actors.size(); ++i)
    {
        if (world->actors[i] != NULL && world->actors[i]->id == id)
        {
            world->actors[i].reset();
            return TL_OK;
        }
    }
    return TL_ERR_INVALID_ARG;
}

extern "C" tl_result tl_world_step(tl_world* world, float wall_dt_seconds,
                                     uint32_t max_substeps, uint32_t* out_substeps_run)
{
    if (out_substeps_run != NULL)
        *out_substeps_run = 0;
    if (world == NULL || !isFinite(wall_dt_seconds) || wall_dt_seconds < 0.f || max_substeps == 0)
        return TL_ERR_INVALID_ARG;

    world->remainder_seconds += static_cast<double>(wall_dt_seconds);
    const double fixed_dt = static_cast<double>(TL_PHYSICS_DT);
    uint32_t steps = 0;
    const double maximum_catch_up = fixed_dt * static_cast<double>(max_substeps);
    if (world->remainder_seconds >= maximum_catch_up)
    {
        steps = max_substeps;
        world->remainder_seconds = std::fmod(world->remainder_seconds, fixed_dt);
    }
    else
    {
        steps = static_cast<uint32_t>(world->remainder_seconds / fixed_dt);
        world->remainder_seconds -= static_cast<double>(steps) * fixed_dt;
    }

    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    for (uint32_t i = 0; i < steps; ++i)
        runSubstep(*world);
    const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now();
    world->last_step_ms = std::chrono::duration<double, std::milli>(end - start).count();
    world->total_step_ms += world->last_step_ms;
    ++world->timed_step_calls;

    if (out_substeps_run != NULL)
        *out_substeps_run = steps;
    return TL_OK;
}

extern "C" tl_result tl_actor_set_control(tl_world* world, tl_actor_id id,
                                            tl_control control, float value)
{
    Actor* actor = findActor(world, id);
    if (actor == NULL || control < TL_CTRL_THROTTLE || control >= TL_CTRL_COUNT || !isFinite(value))
        return TL_ERR_INVALID_ARG;
    actor->controls[control] = value;
    return TL_OK;
}

extern "C" tl_result tl_actor_set_gear(tl_world* world, tl_actor_id id, int gear)
{
    Actor* actor = findActor(world, id);
    if (actor == NULL)
        return TL_ERR_INVALID_ARG;
    actor->gear = gear;
    return TL_OK;
}

extern "C" tl_result tl_actor_read_nodes(const tl_world* world, tl_actor_id id,
                                           tl_vec3* out_positions, size_t capacity,
                                           size_t* out_written)
{
    if (out_written != NULL)
        *out_written = 0;
    const Actor* actor = findActor(world, id);
    if (actor == NULL || out_written == NULL || (capacity != 0 && out_positions == NULL))
        return TL_ERR_INVALID_ARG;
    if (capacity < actor->nodes.size())
    {
        *out_written = actor->nodes.size();
        return TL_ERR_UNSUPPORTED;
    }
    for (size_t i = 0; i < actor->nodes.size(); ++i)
        out_positions[i] = toC(actor->nodes[i].abs_position);
    *out_written = actor->nodes.size();
    return TL_OK;
}

extern "C" tl_result tl_actor_read_state(const tl_world* world, tl_actor_id id,
                                           tl_actor_state* out_state)
{
    const Actor* actor = findActor(world, id);
    if (actor == NULL || out_state == NULL)
        return TL_ERR_INVALID_ARG;

    Vec3 position;
    Vec3 velocity;
    for (size_t i = 0; i < actor->nodes.size(); ++i)
    {
        position += actor->nodes[i].abs_position;
        velocity += actor->nodes[i].velocity;
    }
    const float inverse_count = 1.f / static_cast<float>(actor->nodes.size());
    position *= inverse_count;
    velocity *= inverse_count;
    out_state->position = toC(position);
    out_state->velocity = toC(velocity);
    out_state->engine_rpm = 0.f;
    out_state->wheel_speed = 0.f;
    out_state->gear = actor->gear;
    out_state->node_count = static_cast<uint32_t>(actor->nodes.size());
    out_state->beam_count = static_cast<uint32_t>(actor->beams.size());
    uint32_t broken = 0;
    for (size_t i = 0; i < actor->beams.size(); ++i)
        broken += actor->beams[i].disabled ? 1u : 0u;
    out_state->broken_beam_count = broken;
    return TL_OK;
}

extern "C" void tl_world_get_perf(const tl_world* world, tl_perf_stats* out_stats)
{
    if (out_stats == NULL)
        return;
    std::memset(out_stats, 0, sizeof(*out_stats));
    if (world == NULL)
        return;
    out_stats->last_step_ms = world->last_step_ms;
    if (world->timed_step_calls != 0)
        out_stats->avg_step_ms = world->total_step_ms / static_cast<double>(world->timed_step_calls);
    for (size_t i = 0; i < world->actors.size(); ++i)
    {
        if (world->actors[i] == NULL)
            continue;
        ++out_stats->active_actors;
        out_stats->total_nodes += static_cast<uint32_t>(world->actors[i]->nodes.size());
        out_stats->total_beams += static_cast<uint32_t>(world->actors[i]->beams.size());
    }
}

extern "C" const char* tl_build_info(void)
{
#if defined(TL_SOLVER_FAST_MATH_BUILD)
    static const char info[] = "Trussline solver seed; fast-math=on; fp-contract=compiler; fixed-dt=0.0005";
#else
    static const char info[] = "Trussline solver seed; fast-math=off; fp-contract=off; fixed-dt=0.0005";
#endif
    return info;
}
