/*
    Explicit adapters between the solver-side POD Vec3 and OGRE.
    Keep this header out of the extracted solver boundary.

    In a TL_SOLVER_STANDALONE build the sim vector type IS Vec3, so both
    adapters degenerate to identity copies with the same names - call sites
    written against the OGRE crossing compile unchanged.
*/

#pragma once

#include "Vec3.h"

#ifndef TL_SOLVER_STANDALONE

#include <Ogre.h>

namespace RoR {

inline Vec3 ToVec3(const Ogre::Vector3& value)
{
    return Vec3(value.x, value.y, value.z);
}

inline Ogre::Vector3 ToOgreVector3(const Vec3& value)
{
    return Ogre::Vector3(value.x, value.y, value.z);
}

} // namespace RoR

#else // TL_SOLVER_STANDALONE

namespace RoR {

inline Vec3 ToVec3(const Vec3& value) { return value; }
inline Vec3 ToOgreVector3(const Vec3& value) { return value; }

} // namespace RoR

#endif // TL_SOLVER_STANDALONE
