// Trussline solver harness - builds a real RoR::Actor from a TLSCENE file.
// See harness_actor_factory.h for the contract.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#define TL_SOLVER_STANDALONE 1
#include "harness_actor_factory.h"

#include "Actor.h"
#include "PointColDetector.h"
#include "SimConstants.h"
#include "SimData.h"

#include <cmath>
#include <cstdint>
#include <vector>

using namespace RoR;

namespace RoR
{
struct HarnessActorFactoryAccess
{
    static void FinishWheels(Actor* actor)
    {
        actor->m_num_proped_wheels = 0;
        actor->m_avg_proped_wheel_radius = 0.f;
        actor->m_wheel_node_count = 0;
        for (int i = 0; i < actor->ar_num_wheels; ++i)
        {
            const wheel_t& wheel = actor->ar_wheels[i];
            actor->m_wheel_node_count += wheel.wh_num_nodes;
            if (wheel.wh_propulsed != WheelPropulsion::NONE)
            {
                actor->m_proped_wheel_pairs[actor->m_num_proped_wheels++] = i;
                actor->m_avg_proped_wheel_radius += wheel.wh_radius;
            }
        }
        if (actor->m_num_proped_wheels > 0)
            actor->m_avg_proped_wheel_radius /= actor->m_num_proped_wheels;
    }

    static bool InstallDisposeAndVerify(Actor* actor, std::string& out_error)
    {
        if (actor == nullptr || actor->ar_state == ActorState::DISPOSED ||
            actor->m_inter_point_col_detector != nullptr ||
            actor->m_intra_point_col_detector != nullptr ||
            actor->m_transfer_case != nullptr || actor->m_num_axle_diffs != 0 ||
            actor->m_num_wheel_diffs != 0)
        {
            out_error = "actor is not a fresh disposal fixture";
            return false;
        }

        // Mirror the application manager/script owner. Each PointColDetector
        // also holds an intrusive ActorPtr back to this Actor; without this
        // outer reference the first detector deletion could delete the Actor
        // while DisposePhysicsResources is still executing.
        actor->AddRef();
        actor->m_inter_point_col_detector = new PointColDetector(actor);
        actor->m_intra_point_col_detector = new PointColDetector(actor);
        actor->m_transfer_case = new TransferCase(0, 1, true, true, std::vector<float>(1, 1.f));
        actor->m_axle_diffs[0] = new Differential();
        actor->m_num_axle_diffs = 1;
        actor->m_wheel_diffs[0] = new Differential();
        actor->m_num_wheel_diffs = 1;

        actor->DisposePhysicsResources();
        const bool valid = actor->ar_state == ActorState::DISPOSED &&
            actor->m_inter_point_col_detector == nullptr &&
            actor->m_intra_point_col_detector == nullptr;
        const bool counts_cleared = actor->m_num_axle_diffs == 0 &&
            actor->m_num_wheel_diffs == 0 && actor->ar_num_nodes == 0 &&
            actor->ar_num_beams == 0 && actor->ar_num_shocks == 0 &&
            actor->ar_num_rotators == 0 && actor->ar_num_wings == 0;
        if (!valid || !counts_cleared)
        {
            out_error = "production physics disposal left live state or counts";
        }
        actor->Release(); // Drops the outer owner and executes the real destructor.
        return valid && counts_cleared;
    }
};
} // namespace RoR

namespace
{

// Inverses of the exporter's explicit ABI maps (ActorSceneExport.cpp). The
// ABI numbering intentionally differs from the production enums; keep these
// as explicit switches, not casts.
SpecialBeam BoundedFromAbi(uint32_t abi)
{
    switch (abi)
    {
    case 0: return SpecialBeam::NOSHOCK;
    case 1: return SpecialBeam::SHOCK1;
    case 2: return SpecialBeam::TRIGGER;
    case 3: return SpecialBeam::SHOCK2;
    case 4: return SpecialBeam::SHOCK3;
    case 5: return SpecialBeam::SUPPORTBEAM;
    case 6: return SpecialBeam::ROPE;
    default: return SpecialBeam::NOSHOCK;
    }
}

BeamType BeamTypeFromAbi(uint32_t abi)
{
    switch (abi)
    {
    case 0: return BeamType::BEAM_NORMAL;
    case 1: return BeamType::BEAM_HYDRO;
    case 2: return BeamType::BEAM_VIRTUAL;
    default: return BeamType::BEAM_NORMAL;
    }
}

BitMask_t HydroFlagsFromAbi(uint32_t abi)
{
    BitMask_t out = 0;
    if (abi & (1u << 0)) out |= HYDRO_FLAG_SPEED;
    if (abi & (1u << 1)) out |= HYDRO_FLAG_DIR;
    if (abi & (1u << 2)) out |= HYDRO_FLAG_AILERON;
    if (abi & (1u << 3)) out |= HYDRO_FLAG_RUDDER;
    if (abi & (1u << 4)) out |= HYDRO_FLAG_ELEVATOR;
    if (abi & (1u << 5)) out |= HYDRO_FLAG_REV_AILERON;
    if (abi & (1u << 6)) out |= HYDRO_FLAG_REV_RUDDER;
    if (abi & (1u << 7)) out |= HYDRO_FLAG_REV_ELEVATOR;
    return out;
}

WheelBraking WheelBrakingFromAbi(uint32_t abi)
{
    switch (abi)
    {
    case TL_WHEEL_BRAKING_NONE:                 return WheelBraking::NONE;
    case TL_WHEEL_BRAKING_FOOT_HAND:            return WheelBraking::FOOT_HAND;
    case TL_WHEEL_BRAKING_FOOT_HAND_SKID_LEFT:  return WheelBraking::FOOT_HAND_SKID_LEFT;
    case TL_WHEEL_BRAKING_FOOT_HAND_SKID_RIGHT: return WheelBraking::FOOT_HAND_SKID_RIGHT;
    case TL_WHEEL_BRAKING_FOOT_ONLY:            return WheelBraking::FOOT_ONLY;
    default:                                    return WheelBraking::NONE;
    }
}

WheelPropulsion WheelPropulsionFromAbi(uint32_t abi)
{
    switch (abi)
    {
    case TL_WHEEL_PROPULSION_NONE:     return WheelPropulsion::NONE;
    case TL_WHEEL_PROPULSION_FORWARD:  return WheelPropulsion::FORWARD;
    case TL_WHEEL_PROPULSION_BACKWARD: return WheelPropulsion::BACKWARD;
    default:                           return WheelPropulsion::NONE;
    }
}

const uint32_t TLBEAM_DISABLED = 1u << 8;
const uint32_t TLBEAM_BOUNDED_MASK = 0xFFu;

} // namespace

RoR::Actor* harness::BuildActor(const tlscene::Scene& scene, std::string& out_error,
                                RoR::ActorManager* manager,
                                int instance_id, int vector_index)
{
    // --- Reject what the file format cannot faithfully round-trip -----------
    for (size_t i = 0; i < scene.beams.size(); ++i)
    {
        if (BoundedFromAbi(scene.beams[i].flags & TLBEAM_BOUNDED_MASK) == SpecialBeam::TRIGGER)
        {
            out_error = "beam " + std::to_string(i) + " is a TRIGGER; trigger command state is not in TLSCENE";
            return nullptr;
        }
    }
    for (size_t i = 0; i < scene.hydros.size(); ++i)
    {
        if (scene.hydros[i].has_animators)
        {
            out_error = "hydro " + std::to_string(i) + " has animators; animator flags are not in TLSCENE";
            return nullptr;
        }
        if (scene.hydros[i].inertia_has_curves)
        {
            out_error = "hydro " + std::to_string(i) + " has inertia curves; curve tables are not in TLSCENE";
            return nullptr;
        }
    }

    // --- Construct through the real (relocated) constructor -----------------
    ActorSpawnRequest rq;
    rq.asr_cache_entry = new CacheEntry();
    rq.asr_cache_entry->fname = "harness-tlscene";
    rq.asr_position = SimVec3(scene.origin.x, scene.origin.y, scene.origin.z);

    Actor* actor = new Actor(static_cast<ActorInstanceID_t>(instance_id), vector_index,
                             RigDef::DocumentPtr(), rq, manager);

    const int node_count = static_cast<int>(scene.nodes.size());
    const int beam_count = static_cast<int>(scene.beams.size());

    if (scene.wheels.size() > MAX_WHEELS)
    {
        out_error = "scene exceeds Actor::MAX_WHEELS";
        return nullptr;
    }

    actor->ar_origin = SimVec3(scene.origin.x, scene.origin.y, scene.origin.z);

    // --- Nodes (exporter wrote RelPosition; Abs = origin + Rel) -------------
    actor->ar_nodes = new node_t[node_count];
    actor->ar_num_nodes = node_count;
    for (int i = 0; i < node_count; ++i)
    {
        const tl_node_desc& src = scene.nodes[static_cast<size_t>(i)];
        node_t& n = actor->ar_nodes[i];
        n.pos = static_cast<NodeNum_t>(i);
        n.RelPosition = SimVec3(src.position.x, src.position.y, src.position.z);
        n.AbsPosition = actor->ar_origin + n.RelPosition;
        n.mass = src.mass;
        actor->ar_total_mass += n.mass;
        // TLSCENE carries no per-node coefficients; use the spawner defaults
        // (SimConstants.h). Documented V-71 limitation: trucks overriding
        // these per node get the default ground/drag response here instead.
        n.friction_coef = NODE_FRICTION_COEF_DEFAULT;
        n.surface_coef = NODE_SURFACE_COEF_DEFAULT;
        n.volume_coef = NODE_VOLUME_COEF_DEFAULT;
        n.nd_immovable = (src.flags & TL_NODE_IMMOVABLE) != 0;
        n.nd_no_ground_contact = (src.flags & TL_NODE_NO_GROUND_CONTACT) != 0;
        n.nd_cab_node = (src.flags & TL_NODE_CAB) != 0;
    }

    // --- Beams --------------------------------------------------------------
    actor->ar_beams = new beam_t[beam_count];
    actor->ar_num_beams = beam_count;
    for (int i = 0; i < beam_count; ++i)
    {
        const tl_beam_desc& src = scene.beams[static_cast<size_t>(i)];
        beam_t& b = actor->ar_beams[i];
        b.p1 = &actor->ar_nodes[src.node_a];
        b.p2 = &actor->ar_nodes[src.node_b];
        b.k = src.spring;
        b.d = src.damping;
        b.L = src.length;
        b.refL = src.length; // spawner invariant: refL == L at spawn
        b.bounded = BoundedFromAbi(src.flags & TLBEAM_BOUNDED_MASK);
        b.bm_type = BeamTypeFromAbi(src.beam_type);
        b.bm_disabled = (src.flags & TLBEAM_DISABLED) != 0;
        b.shortbound = src.shortbound;
        b.longbound = src.longbound;
        b.maxposstress = src.maxposstress;
        b.maxnegstress = src.maxnegstress;
        b.minmaxposnegstress = src.minmaxposnegstress;
        b.strength = src.strength;
        b.initial_beam_strength = src.strength;
        b.plastic_coef = src.plastic_coef;
    }

    // --- Shocks -------------------------------------------------------------
    // Two producers: SHOCK1 hydro beams need `shock->sbd_spring/sbd_damp`
    // (their out-of-bounds interpolation target, exported per beam as
    // interp_spring/interp_damp), and SHOCK2/SHOCK3 beams need their full
    // shock-table record. CalcBeams dereferences `beam.shock` on both paths,
    // so a SHOCK2/3 beam without a table record is unrepresentable.
    std::vector<int> shock_of_beam(static_cast<size_t>(beam_count), -1);
    int shock_count = 0;
    for (int i = 0; i < beam_count; ++i)
    {
        const beam_t& b = actor->ar_beams[i];
        if (b.bounded == SpecialBeam::SHOCK1 && b.bm_type == BeamType::BEAM_HYDRO)
            shock_of_beam[static_cast<size_t>(i)] = shock_count++;
    }
    for (size_t s = 0; s < scene.shocks.size(); ++s)
    {
        const uint32_t bi = scene.shocks[s].beam_index;
        if (bi >= static_cast<uint32_t>(beam_count))
        {
            out_error = "shock record " + std::to_string(s) + " references out-of-range beam";
            return nullptr;
        }
        if (shock_of_beam[bi] == -1)
            shock_of_beam[bi] = shock_count++;
    }
    for (int i = 0; i < beam_count; ++i)
    {
        const beam_t& b = actor->ar_beams[i];
        if ((b.bounded == SpecialBeam::SHOCK2 || b.bounded == SpecialBeam::SHOCK3) &&
            shock_of_beam[static_cast<size_t>(i)] == -1)
        {
            out_error = "beam " + std::to_string(i) + " is SHOCK2/SHOCK3 but has no shock-table record";
            return nullptr;
        }
    }

    actor->ar_shocks = new shock_t[shock_count > 0 ? shock_count : 1]; // shock_t() memsets
    actor->ar_num_shocks = shock_count;
    for (int i = 0; i < beam_count; ++i)
    {
        const int si = shock_of_beam[static_cast<size_t>(i)];
        if (si == -1)
            continue;
        shock_t& sh = actor->ar_shocks[si];
        sh.beamid = i;
        actor->ar_beams[i].shock = &sh;
        if (actor->ar_beams[i].bounded == SpecialBeam::SHOCK1)
        {
            // interp_spring/interp_damp were resolved by the exporter from
            // this beam's set_beam_defaults; write them back where CalcBeams
            // reads them.
            sh.sbd_spring = scene.beams[static_cast<size_t>(i)].interp_spring;
            sh.sbd_damp = scene.beams[static_cast<size_t>(i)].interp_damp;
        }
    }
    for (size_t s = 0; s < scene.shocks.size(); ++s)
    {
        const tl_shock_desc& src = scene.shocks[s];
        shock_t& sh = actor->ar_shocks[shock_of_beam[src.beam_index]];
        const beam_t& b = actor->ar_beams[src.beam_index];
        sh.flags |= (b.bounded == SpecialBeam::SHOCK3) ? SHOCK_FLAG_ISSHOCK3 : SHOCK_FLAG_ISSHOCK2;
        if (src.flags & TL_SHOCK_SOFTBUMP)
            sh.flags |= SHOCK_FLAG_SOFTBUMP;
        sh.springin = src.springin;
        sh.dampin = src.dampin;
        sh.sprogin = src.sprogin;
        sh.dprogin = src.dprogin;
        sh.springout = src.springout;
        sh.dampout = src.dampout;
        sh.sprogout = src.sprogout;
        sh.dprogout = src.dprogout;
        sh.splitin = src.splitin;
        sh.dslowin = src.dslowin;
        sh.dfastin = src.dfastin;
        sh.splitout = src.splitout;
        sh.dslowout = src.dslowout;
        sh.dfastout = src.dfastout;
        sh.sbd_spring = src.sbd_spring;
        sh.sbd_damp = src.sbd_damp;
    }

    // --- Hydros -------------------------------------------------------------
    for (size_t h = 0; h < scene.hydros.size(); ++h)
    {
        const tl_hydro_desc& src = scene.hydros[h];
        if (src.beam_index >= static_cast<uint32_t>(beam_count))
        {
            out_error = "hydro record " + std::to_string(h) + " references out-of-range beam";
            return nullptr;
        }
        hydrobeam_t hb;
        hb.hb_beam_index = static_cast<uint16_t>(src.beam_index);
        hb.hb_ref_length = src.ref_length;
        hb.hb_speed = src.speed;
        hb.hb_flags = HydroFlagsFromAbi(src.flags);
        // hb_anim_flags stays 0 (animator scenes rejected above); hb_inertia
        // stays curve-less, which the production CmdKeyInertia treats as a
        // pure pass-through.
        actor->ar_hydros.push_back(hb);
    }

    // --- Wheels ------------------------------------------------------------
    // Reconstruct only the production CalcWheels inputs carried by TLSCENE5.
    // Engine and differential objects remain absent, so this covers wheel
    // kinematics/contact/braking state but does not invent drivetrain state.
    actor->ar_num_wheels = static_cast<int>(scene.wheels.size());
    for (int i = 0; i < actor->ar_num_wheels; ++i)
    {
        const tl_wheel_desc& src = scene.wheels[static_cast<size_t>(i)];
        if (src.node_count == 0 || src.node_count > TL_WHEEL_NODE_CAPACITY ||
            (src.node_count & 1u) != 0)
        {
            out_error = "wheel " + std::to_string(i) + " has invalid node count";
            return nullptr;
        }
        if (src.arm_node >= static_cast<uint32_t>(node_count) ||
            src.near_attach_node >= static_cast<uint32_t>(node_count) ||
            src.axis_node_0 >= static_cast<uint32_t>(node_count) ||
            src.axis_node_1 >= static_cast<uint32_t>(node_count) ||
            src.axis_node_0 == src.axis_node_1 ||
            src.braking > TL_WHEEL_BRAKING_FOOT_ONLY ||
            src.propulsion > TL_WHEEL_PROPULSION_BACKWARD ||
            !std::isfinite(src.radius) || src.radius <= 0.f ||
            !std::isfinite(src.mass) || src.mass <= 0.f)
        {
            out_error = "wheel " + std::to_string(i) + " has invalid attachment or scalar data";
            return nullptr;
        }

        wheel_t& wheel = actor->ar_wheels[i];
        wheel.wh_num_nodes = static_cast<int>(src.node_count);
        for (uint32_t n = 0; n < src.node_count; ++n)
        {
            if (src.nodes[n] >= static_cast<uint32_t>(node_count))
            {
                out_error = "wheel " + std::to_string(i) + " references out-of-range node";
                return nullptr;
            }
            wheel.wh_nodes[n] = &actor->ar_nodes[src.nodes[n]];
        }
        wheel.wh_braking = WheelBrakingFromAbi(src.braking);
        wheel.wh_propulsed = WheelPropulsionFromAbi(src.propulsion);
        wheel.wh_arm_node = &actor->ar_nodes[src.arm_node];
        wheel.wh_near_attach_node = &actor->ar_nodes[src.near_attach_node];
        wheel.wh_axis_node_0 = &actor->ar_nodes[src.axis_node_0];
        wheel.wh_axis_node_1 = &actor->ar_nodes[src.axis_node_1];
        wheel.wh_radius = src.radius;
        wheel.wh_mass = src.mass;
        wheel.wh_alb_coef = 1.f;
        wheel.wh_tc_coef = 1.f;
        wheel.wh_is_detached = false;
    }
    RoR::HarnessActorFactoryAccess::FinishWheels(actor);

    // --- Connectivity (mirrors ActorSpawner's adjacency build) --------------
    actor->ar_node_to_beam_connections.assign(static_cast<size_t>(node_count), std::vector<int>());
    actor->ar_node_to_node_connections.assign(static_cast<size_t>(node_count), std::vector<int>());
    for (int i = 0; i < beam_count; ++i)
    {
        const tl_beam_desc& src = scene.beams[static_cast<size_t>(i)];
        actor->ar_node_to_beam_connections[src.node_a].push_back(i);
        actor->ar_node_to_beam_connections[src.node_b].push_back(i);
        actor->ar_node_to_node_connections[src.node_a].push_back(static_cast<int>(src.node_b));
        actor->ar_node_to_node_connections[src.node_b].push_back(static_cast<int>(src.node_a));
    }

    return actor;
}

bool harness::DisposeActorPhysicsForTest(RoR::Actor* actor, std::string& out_error)
{
    if (!RoR::HarnessActorFactoryAccess::InstallDisposeAndVerify(actor, out_error))
        return false;
    return true;
}
