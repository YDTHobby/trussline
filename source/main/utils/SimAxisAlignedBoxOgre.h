/* Explicit adapters between the simulation AABB and OGRE. */

#pragma once

#include "SimAxisAlignedBox.h"

#include <OgreAxisAlignedBox.h>

namespace RoR {

inline SimAxisAlignedBox ToSimAxisAlignedBox(const Ogre::AxisAlignedBox& value)
{
    SimAxisAlignedBox result;
    if (value.isInfinite())
    {
        result.setInfinite();
    }
    else if (!value.isNull())
    {
        result = SimAxisAlignedBox(
            value.getMinimum().x, value.getMinimum().y, value.getMinimum().z,
            value.getMaximum().x, value.getMaximum().y, value.getMaximum().z);
    }
    return result;
}

inline Ogre::AxisAlignedBox ToOgreAxisAlignedBox(const SimAxisAlignedBox& value)
{
    if (value.isNull())
        return Ogre::AxisAlignedBox::BOX_NULL;
    if (value.isInfinite())
        return Ogre::AxisAlignedBox::BOX_INFINITE;

    return Ogre::AxisAlignedBox(
        value.getMinimum().x, value.getMinimum().y, value.getMinimum().z,
        value.getMaximum().x, value.getMaximum().y, value.getMaximum().z);
}

} // namespace RoR
