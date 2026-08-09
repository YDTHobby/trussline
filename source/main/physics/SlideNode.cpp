/*
    This source file is part of Rigs of Rods
    Copyright 2005-2012 Pierre-Michel Ricordel
    Copyright 2007-2012 Thomas Fischer
    Copyright 2009 Christopher Ritchey
    Copyright 2018 Petr Ohlidal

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

/// @file SlideNode.cpp
/// @author Christopher Ritchey
/// @date 10/30/2009

#include "SlideNode.h"

#include "SimData.h"
#include "SlideNodeMath.h"
#include "Vec3Ogre.h"

#include <cassert>

using namespace RoR;

/**
 * Find the point on a line defined by pt1 and pt2 that
 * is nearest to a given point tp
 *       tp
 *       /|
 *    A / |
 *     /  |
 *    /   |
 *  pt1---o--------------pt2
 *     B'      B
 *
 * @param pt1 origin of two beams
 * @param pt2 end point of beam being projected onto
 * @param tp end point of beam being projected
 * @return point is space from origin
 */
// SLIDE NODES IMPLEMENTATION //////////////////////////////////////////////////
SlideNode::SlideNode(node_t* slidingNode, RailGroup* slidingRail):

    m_sliding_node(slidingNode),
    m_sliding_beam(NULL),
    m_initial_railgroup(slidingRail),
    m_cur_railgroup(m_initial_railgroup),
    m_cur_rail_seg(NULL),
    m_node_forces_ratio(0.0f),

    m_initial_threshold(0.0f),
    m_cur_threshold(0.0f),
    m_spring_rate(9000000),
    m_break_force(std::numeric_limits<SimReal>::infinity()), // beam won't break

    m_attach_rate(1.0f),
    m_attach_distance(0.1f),
    sn_attach_foreign(false),
    sn_attach_self(false),
    sn_slide_broken(false)
{
    // make sure they exist
    assert( m_sliding_node );
}

void SlideNode::UpdateForces(float dt)
{
    // only do calcs if we have a beam to slide on
    if (!m_sliding_beam || m_sliding_beam->bm_broken || sn_slide_broken)
    {
        return;
    }

    // the threshold changes when attaching a node to a beam, if it's more than
    // the initial amount then then we're still attaching.
    if (m_cur_threshold > m_initial_threshold)
    {
        m_cur_threshold -= (m_attach_rate * dt);
    }

    Vec3 perpForces = this->CalcCorrectiveForces();
    // perpendicular Forces are distributed according to the position along the Beam
    if (perpForces.length() > m_break_force)
    {
        sn_slide_broken = true;
    }

    m_sliding_node->Forces += ToOgreVector3(-perpForces);
    m_sliding_beam->p1->Forces += ToOgreVector3(perpForces * (1 - m_node_forces_ratio));
    m_sliding_beam->p2->Forces += ToOgreVector3(perpForces * m_node_forces_ratio);
}

RailSegment* RailGroup::FindClosestSegment(const Vec3& point)
{
    float closest_dist_sq = SlideNode::getLenTo(&this->rg_segments[0], point);
    size_t closest_seg = 0;

    for (size_t i = 1; i < this->rg_segments.size(); ++i)
    {
        const float dist_sq = SlideNode::getLenTo(&this->rg_segments[i], point);
        if (dist_sq < closest_dist_sq)
        {
            closest_dist_sq = dist_sq;
            closest_seg = i;
        }
    }

    return &this->rg_segments[closest_seg];
}

RailSegment* RailSegment::CheckCurSlideSegment(const Vec3& point)
{
    float closest_dist_sq = SlideNode::getLenTo(this, point);
    RailSegment* closest_seg = this;

    if (this->rs_prev != nullptr)
    {
        const float dist_sq = SlideNode::getLenTo(this->rs_prev, point);
        if (dist_sq < closest_dist_sq)
        {
            closest_seg = this->rs_prev;
            closest_dist_sq = dist_sq;
        }
    }

    if (this->rs_next != nullptr)
    {
        const float dist_sq = SlideNode::getLenTo(this->rs_next, point);
        if (dist_sq < closest_dist_sq)
        {
            closest_seg = this->rs_next;
        }
    }

    return closest_seg;
}

int SlideNode::GetSlideNodeId()
{
    return m_sliding_node->pos;
}

void SlideNode::UpdatePosition()
{
    // only do calcs if we have a beam to slide on
    if (!m_sliding_beam || m_sliding_beam->bm_broken)
    {
        m_ideal_position = ToVec3(m_sliding_node->AbsPosition);
        return;
    }

    // find which beam to use
    m_cur_rail_seg = m_cur_rail_seg->CheckCurSlideSegment(ToVec3(m_sliding_node->AbsPosition));
    m_sliding_beam = m_cur_rail_seg->rs_beam;

    // Get vector for beam
    Vec3 b = ToVec3(m_sliding_beam->p2->AbsPosition) - ToVec3(m_sliding_beam->p1->AbsPosition);

    // pre-compute normal
    const SimReal bLen = b.normalise();

    // Get dot product along the b beam
    const SimReal aDotBUnit = (ToVec3(m_sliding_node->AbsPosition) - ToVec3(m_sliding_beam->p1->AbsPosition)).dotProduct(b);

    // constrain Value between the two end points
    const SimReal len = std::max(0.0f, std::min(aDotBUnit, bLen));
    m_ideal_position = ToVec3(m_sliding_beam->p1->AbsPosition) + b * len;

    // calculate(cache) the ratio between the the two end points,
    // if bLen = 0.0f it means the beam is zero length so pick an end point
    m_node_forces_ratio = (bLen > 0.0f) ? len / bLen : 0.0f;
}

Vec3 SlideNode::GetSlideNodePosition() const
{
    return ToVec3(m_sliding_node->AbsPosition);
}

void SlideNode::ResetPositions()
{
    if (m_cur_railgroup != nullptr)
    {
        m_cur_rail_seg = m_cur_railgroup->FindClosestSegment(ToVec3(m_sliding_node->AbsPosition));
        m_sliding_beam = (m_cur_rail_seg ? m_cur_rail_seg->rs_beam : nullptr);
        this->UpdatePosition();
    }
}

SimReal SlideNode::getLenTo(const RailGroup* group, const Vec3& point)
{
    if (!group)
        return std::numeric_limits<SimReal>::infinity();

    return getLenTo(&group->rg_segments[0], point);
}

SimReal SlideNode::getLenTo(const RailSegment* rail, const Vec3& point)
{
    if (!rail)
        return std::numeric_limits<SimReal>::infinity();

    return getLenTo(rail->rs_beam, point);
}

SimReal SlideNode::getLenTo(const beam_t* beam, const Vec3& point)
{
    if (!beam)
        return std::numeric_limits<SimReal>::infinity();

    return (NearestPointOnLine(ToVec3(beam->p1->AbsPosition), ToVec3(beam->p2->AbsPosition), point) - point).length();
}

SimReal SlideNode::getLenTo(const RailGroup* group) const
{
    return getLenTo(group, ToVec3(m_sliding_node->AbsPosition));
}

SimReal SlideNode::getLenTo(const RailSegment* rail) const
{
    return getLenTo(rail, ToVec3(m_sliding_node->AbsPosition));
}

SimReal SlideNode::getLenTo(const beam_t* beam) const
{
    return getLenTo(beam, ToVec3(m_sliding_node->AbsPosition));
}

Vec3 SlideNode::CalcCorrectiveForces()
{
    Vec3 force = (m_ideal_position - ToVec3(m_sliding_node->AbsPosition));
    const SimReal beamLen = std::max(0.0f, force.normalise() - m_cur_threshold);
    const SimReal forceLen = -m_spring_rate * beamLen;
    return (force * forceLen);
}
