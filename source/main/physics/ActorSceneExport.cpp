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

#include "ActorSceneExport.h"

#include "Actor.h"
#include "ActorNotify.h"
#include "SimConstants.h"
#include "SimData.h"

#include <cstdint>
#include <fstream>
#include <vector>

using namespace RoR;

// Mirrors of the public C ABI's flag values. Kept as local constants rather
// than including the solver header, which is not part of the application build.
static const uint32_t TLNODE_IMMOVABLE         = 1u << 0;
static const uint32_t TLNODE_NO_GROUND_CONTACT = 1u << 1;
static const uint32_t TLNODE_CAB               = 1u << 2;
static const uint32_t TLBEAM_DISABLED          = 1u << 8;

/// `HYDRO_FLAG_*` are RoR bitmask values; write the ABI's own bits explicitly.
static uint32_t MapHydroFlagsToAbi(BitMask_t flags)
{
    uint32_t out = 0;
    if (flags & HYDRO_FLAG_SPEED)        out |= 1u << 0;
    if (flags & HYDRO_FLAG_DIR)          out |= 1u << 1;
    if (flags & HYDRO_FLAG_AILERON)      out |= 1u << 2;
    if (flags & HYDRO_FLAG_RUDDER)       out |= 1u << 3;
    if (flags & HYDRO_FLAG_ELEVATOR)     out |= 1u << 4;
    if (flags & HYDRO_FLAG_REV_AILERON)  out |= 1u << 5;
    if (flags & HYDRO_FLAG_REV_RUDDER)   out |= 1u << 6;
    if (flags & HYDRO_FLAG_REV_ELEVATOR) out |= 1u << 7;
    return out;
}

/// `BeamType` is a RoR enum; write the ABI's own numbering explicitly.
static uint32_t MapBeamTypeToAbi(BeamType type)
{
    switch (type)
    {
    case BeamType::BEAM_NORMAL:  return 0;
    case BeamType::BEAM_HYDRO:   return 1;
    case BeamType::BEAM_VIRTUAL: return 2;
    default:                     return 0;
    }
}

/// `SpecialBeam` and the ABI's `tl_beam_flags` are ordered differently; this is
/// the explicit mapping, not a cast. See the header for why that matters.
static uint32_t MapBoundedToAbi(SpecialBeam bounded)
{
    switch (bounded)
    {
    case SpecialBeam::NOSHOCK:     return 0;
    case SpecialBeam::SHOCK1:      return 1;
    case SpecialBeam::TRIGGER:     return 2;
    case SpecialBeam::SHOCK2:      return 3;
    case SpecialBeam::SHOCK3:      return 4;
    case SpecialBeam::SUPPORTBEAM: return 5;
    case SpecialBeam::ROPE:        return 6;
    default:                       return 0;
    }
}

static uint32_t MapWheelBrakingToAbi(WheelBraking braking)
{
    switch (braking)
    {
    case WheelBraking::NONE:                 return 0;
    case WheelBraking::FOOT_HAND:            return 1;
    case WheelBraking::FOOT_HAND_SKID_LEFT:  return 2;
    case WheelBraking::FOOT_HAND_SKID_RIGHT: return 3;
    case WheelBraking::FOOT_ONLY:            return 4;
    default:                                 return 0;
    }
}

static uint32_t MapWheelPropulsionToAbi(WheelPropulsion propulsion)
{
    switch (propulsion)
    {
    case WheelPropulsion::NONE:     return 0;
    case WheelPropulsion::FORWARD:  return 1;
    case WheelPropulsion::BACKWARD: return 2;
    default:                        return 0;
    }
}

static uint32_t NodeIndexOrInvalid(const node_t* node)
{
    return node != nullptr ? static_cast<uint32_t>(node->pos) : UINT32_MAX;
}

template <typename T>
static void WritePod(std::ofstream& f, T value)
{
    f.write(reinterpret_cast<const char*>(&value), sizeof(T));
}

bool RoR::ExportActorSolverScene(Actor* actor, std::string const& path)
{
    if (actor == nullptr)
    {
        PutActorSystemNotice("Solver scene export: no actor.");
        return false;
    }

    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f.is_open())
    {
        PutActorSystemNotice("Solver scene export: cannot open '" + path + "'.");
        return false;
    }

    // Inter-actor beams reference another actor's nodes, so their endpoint
    // indices are meaningless in a single-actor scene. Count and report them
    // rather than writing a dangling index.
    uint32_t skipped = 0;
    for (int i = 0; i < actor->ar_num_beams; i++)
    {
        if (actor->ar_beams[i].bm_inter_actor)
            skipped++;
    }

    const uint32_t node_count = static_cast<uint32_t>(actor->ar_num_nodes);
    const uint32_t beam_count = static_cast<uint32_t>(actor->ar_num_beams) - skipped;

    f.write("TLSCENE5", 8);
    WritePod<uint32_t>(f, node_count);
    WritePod<uint32_t>(f, beam_count);
    WritePod<uint32_t>(f, skipped);
    WritePod<float>(f, PHYSICS_DT);
    WritePod<float>(f, actor->ar_origin.x);
    WritePod<float>(f, actor->ar_origin.y);
    WritePod<float>(f, actor->ar_origin.z);

    for (uint32_t i = 0; i < node_count; i++)
    {
        const node_t& n = actor->ar_nodes[i];
        uint32_t flags = 0;
        if (n.nd_immovable)          flags |= TLNODE_IMMOVABLE;
        if (n.nd_no_ground_contact)  flags |= TLNODE_NO_GROUND_CONTACT;
        if (n.nd_cab_node)           flags |= TLNODE_CAB;

        // RelPosition, not AbsPosition: the solver integrates origin-relative
        // positions, and the origin is in the header.
        WritePod<float>(f, static_cast<float>(n.RelPosition.x));
        WritePod<float>(f, static_cast<float>(n.RelPosition.y));
        WritePod<float>(f, static_cast<float>(n.RelPosition.z));
        WritePod<float>(f, static_cast<float>(n.mass));
        WritePod<uint32_t>(f, flags);
    }

    // Output beam indices differ from ar_beams indices once inter-actor beams
    // are skipped; the shock table below needs the output numbering.
    std::vector<uint32_t> out_beam_index(actor->ar_num_beams, 0u);
    uint32_t next_out_index = 0;

    for (int i = 0; i < actor->ar_num_beams; i++)
    {
        const beam_t& b = actor->ar_beams[i];
        if (b.bm_inter_actor)
            continue;
        out_beam_index[i] = next_out_index++;

        uint32_t flags = MapBoundedToAbi(b.bounded);
        if (b.bm_disabled || b.bm_broken)
            flags |= TLBEAM_DISABLED;

        WritePod<uint32_t>(f, static_cast<uint32_t>(b.p1->pos));
        WritePod<uint32_t>(f, static_cast<uint32_t>(b.p2->pos));
        WritePod<float>(f, b.k);
        WritePod<float>(f, b.d);
        WritePod<float>(f, b.L);
        WritePod<uint32_t>(f, flags);
        WritePod<float>(f, b.shortbound);
        WritePod<float>(f, b.longbound);
        WritePod<uint32_t>(f, MapBeamTypeToAbi(b.bm_type));
        WritePod<float>(f, b.maxposstress);
        WritePod<float>(f, b.maxnegstress);
        WritePod<float>(f, b.minmaxposnegstress);
        WritePod<float>(f, b.strength);
        WritePod<float>(f, b.plastic_coef);
        // SHOCK1's out-of-bounds interpolation targets, resolved here so the
        // harness needs no shock_t: hydro shocks interpolate toward their
        // set_beam_defaults values, everything else toward the global defaults.
        if (b.bm_type == BeamType::BEAM_HYDRO && b.shock != nullptr)
        {
            WritePod<float>(f, b.shock->sbd_spring);
            WritePod<float>(f, b.shock->sbd_damp);
        }
        else
        {
            WritePod<float>(f, DEFAULT_SPRING);
            WritePod<float>(f, DEFAULT_DAMP);
        }
    }

    // Shock table: static shocks2/shocks3 rate parameters. Trigger state and
    // trigger-only shocks stay out - the harness kernel excludes trigger logic.
    uint32_t shock_record_count = 0;
    for (int i = 0; i < actor->ar_num_beams; i++)
    {
        const beam_t& b = actor->ar_beams[i];
        if (!b.bm_inter_actor && b.shock != nullptr &&
            (b.bounded == SpecialBeam::SHOCK2 || b.bounded == SpecialBeam::SHOCK3))
            shock_record_count++;
    }
    WritePod<uint32_t>(f, shock_record_count);
    for (int i = 0; i < actor->ar_num_beams; i++)
    {
        const beam_t& b = actor->ar_beams[i];
        if (b.bm_inter_actor || b.shock == nullptr ||
            (b.bounded != SpecialBeam::SHOCK2 && b.bounded != SpecialBeam::SHOCK3))
            continue;

        WritePod<uint32_t>(f, out_beam_index[i]);
        WritePod<float>(f, b.shock->springin);
        WritePod<float>(f, b.shock->dampin);
        WritePod<float>(f, b.shock->sprogin);
        WritePod<float>(f, b.shock->dprogin);
        WritePod<float>(f, b.shock->springout);
        WritePod<float>(f, b.shock->dampout);
        WritePod<float>(f, b.shock->sprogout);
        WritePod<float>(f, b.shock->dprogout);
        WritePod<float>(f, b.shock->splitin);
        WritePod<float>(f, b.shock->dslowin);
        WritePod<float>(f, b.shock->dfastin);
        WritePod<float>(f, b.shock->splitout);
        WritePod<float>(f, b.shock->dslowout);
        WritePod<float>(f, b.shock->dfastout);
        WritePod<float>(f, b.shock->sbd_spring);
        WritePod<float>(f, b.shock->sbd_damp);
        uint32_t shock_flags = 0;
        if (b.shock->flags & SHOCK_FLAG_SOFTBUMP)
            shock_flags |= 1u; // TL_SHOCK_SOFTBUMP
        WritePod<uint32_t>(f, shock_flags);
    }

    // Hydro table: steering/actuator beams. Inter-actor hydro beams (if any)
    // are dropped with the beam they reference.
    uint32_t hydro_record_count = 0;
    for (const hydrobeam_t& h : actor->ar_hydros)
    {
        if (!actor->ar_beams[h.hb_beam_index].bm_inter_actor)
            hydro_record_count++;
    }
    WritePod<uint32_t>(f, hydro_record_count);
    for (const hydrobeam_t& h : actor->ar_hydros)
    {
        if (actor->ar_beams[h.hb_beam_index].bm_inter_actor)
            continue;
        WritePod<uint32_t>(f, out_beam_index[h.hb_beam_index]);
        WritePod<float>(f, h.hb_ref_length);
        WritePod<float>(f, h.hb_speed);
        WritePod<uint32_t>(f, MapHydroFlagsToAbi(h.hb_flags));
        WritePod<uint32_t>(f, h.hb_anim_flags != 0 ? 1u : 0u);
        WritePod<float>(f, h.hb_inertia.GetStartDelay());
        WritePod<float>(f, h.hb_inertia.GetStopDelay());
        const bool has_curves = !h.hb_inertia.GetStartFunction().empty() ||
                                !h.hb_inertia.GetStopFunction().empty();
        WritePod<uint32_t>(f, has_curves ? 1u : 0u);
    }

    // Wheel table: only the spawn-time fields read by production CalcWheels.
    // Editing/render metadata, rim-only nodes and skidmark state stay out.
    const uint32_t wheel_count = static_cast<uint32_t>(actor->ar_num_wheels);
    WritePod<uint32_t>(f, wheel_count);
    for (uint32_t i = 0; i < wheel_count; ++i)
    {
        const wheel_t& wheel = actor->ar_wheels[i];
        WritePod<uint32_t>(f, static_cast<uint32_t>(wheel.wh_num_nodes));
        for (uint32_t n = 0; n < 50u; ++n)
        {
            WritePod<uint32_t>(f,
                n < static_cast<uint32_t>(wheel.wh_num_nodes)
                    ? NodeIndexOrInvalid(wheel.wh_nodes[n])
                    : UINT32_MAX);
        }
        WritePod<uint32_t>(f, NodeIndexOrInvalid(wheel.wh_arm_node));
        WritePod<uint32_t>(f, NodeIndexOrInvalid(wheel.wh_near_attach_node));
        WritePod<uint32_t>(f, NodeIndexOrInvalid(wheel.wh_axis_node_0));
        WritePod<uint32_t>(f, NodeIndexOrInvalid(wheel.wh_axis_node_1));
        WritePod<uint32_t>(f, MapWheelBrakingToAbi(wheel.wh_braking));
        WritePod<uint32_t>(f, MapWheelPropulsionToAbi(wheel.wh_propulsed));
        WritePod<float>(f, static_cast<float>(wheel.wh_radius));
        WritePod<float>(f, static_cast<float>(wheel.wh_mass));
    }

    const bool ok = f.good();
    f.close();

    PutActorSystemNotice(
        "Solver scene export: " + std::to_string(node_count) + " nodes, " +
        std::to_string(beam_count) + " beams, " + std::to_string(wheel_count) +
        " wheels (" + std::to_string(skipped) +
        " inter-actor skipped) -> " + path + (ok ? "" : "  [WRITE FAILED]"));

    return ok;
}
