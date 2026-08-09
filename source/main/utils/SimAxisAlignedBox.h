/*
    This source file is part of Rigs of Rods

    Rigs of Rods is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3.
*/

#pragma once

#include "Vec3.h"

#include <algorithm>

namespace RoR {

/// OGRE-independent axis-aligned box for simulation data and broadphase tests.
class SimAxisAlignedBox
{
public:
    enum Extent
    {
        EXTENT_NULL,
        EXTENT_FINITE,
        EXTENT_INFINITE
    };

    SimAxisAlignedBox() : m_minimum(), m_maximum(), m_extent(EXTENT_NULL) {}

    SimAxisAlignedBox(const Vec3& minimum, const Vec3& maximum) :
        m_minimum(minimum), m_maximum(maximum), m_extent(EXTENT_FINITE)
    {
    }

    SimAxisAlignedBox(float min_x, float min_y, float min_z,
                      float max_x, float max_y, float max_z) :
        m_minimum(min_x, min_y, min_z), m_maximum(max_x, max_y, max_z), m_extent(EXTENT_FINITE)
    {
    }

    void setNull() { m_extent = EXTENT_NULL; }
    void setInfinite() { m_extent = EXTENT_INFINITE; }
    bool isNull() const { return m_extent == EXTENT_NULL; }
    bool isFinite() const { return m_extent == EXTENT_FINITE; }
    bool isInfinite() const { return m_extent == EXTENT_INFINITE; }

    const Vec3& getMinimum() const { return m_minimum; }
    const Vec3& getMaximum() const { return m_maximum; }
    Vec3 getCenter() const { return (m_minimum + m_maximum) * 0.5f; }

    void setMinimum(const Vec3& minimum) { m_minimum = minimum; }
    void setMaximum(const Vec3& maximum) { m_maximum = maximum; }

    void merge(const Vec3& point)
    {
        if (isInfinite())
            return;
        if (isNull())
        {
            m_minimum = point;
            m_maximum = point;
            m_extent = EXTENT_FINITE;
            return;
        }

        m_minimum.x = std::min(m_minimum.x, point.x);
        m_minimum.y = std::min(m_minimum.y, point.y);
        m_minimum.z = std::min(m_minimum.z, point.z);
        m_maximum.x = std::max(m_maximum.x, point.x);
        m_maximum.y = std::max(m_maximum.y, point.y);
        m_maximum.z = std::max(m_maximum.z, point.z);
    }

    void merge(const SimAxisAlignedBox& box)
    {
        if (box.isNull() || isInfinite())
            return;
        if (box.isInfinite())
        {
            setInfinite();
            return;
        }
        if (isNull())
        {
            *this = box;
            return;
        }

        merge(box.getMinimum());
        merge(box.getMaximum());
    }

    bool intersects(const SimAxisAlignedBox& box) const
    {
        if (isNull() || box.isNull())
            return false;
        if (isInfinite() || box.isInfinite())
            return true;

        return !(m_maximum.x < box.m_minimum.x || m_minimum.x > box.m_maximum.x ||
                 m_maximum.y < box.m_minimum.y || m_minimum.y > box.m_maximum.y ||
                 m_maximum.z < box.m_minimum.z || m_minimum.z > box.m_maximum.z);
    }

    bool contains(const Vec3& point) const
    {
        if (isNull())
            return false;
        if (isInfinite())
            return true;

        return point.x >= m_minimum.x && point.x <= m_maximum.x &&
               point.y >= m_minimum.y && point.y <= m_maximum.y &&
               point.z >= m_minimum.z && point.z <= m_maximum.z;
    }

private:
    Vec3 m_minimum;
    Vec3 m_maximum;
    Extent m_extent;
};

} // namespace RoR
