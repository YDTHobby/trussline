/*
    This source file is part of Rigs of Rods

    Rigs of Rods is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3.
*/

#pragma once

#ifndef TL_SOLVER_STANDALONE

#include <OgreMatrix3.h>

namespace RoR
{

// The application path deliberately remains OGRE's exact matrix type. This
// alias only gives renderer-independent storage code a neutral spelling.
using SimMatrix3 = Ogre::Matrix3;

} // namespace RoR

#else

#include "Vec3.h"

#include <cassert>
#include <cmath>
#include <cstddef>

namespace RoR
{

/// Standalone counterpart for the small Matrix3 surface used by static
/// triangle collision. Operation and cofactor order match OGRE 14.5.2.
class SimMatrix3
{
public:
    SimMatrix3() {}

    float* operator[](std::size_t row) { return m[row]; }
    const float* operator[](std::size_t row) const { return m[row]; }

    void SetColumn(std::size_t column, const Vec3& value)
    {
        assert(column < 3);
        m[0][column] = value.x;
        m[1][column] = value.y;
        m[2][column] = value.z;
    }

    SimMatrix3 Inverse(float tolerance = 1e-06f) const
    {
        SimMatrix3 inverse = Zero();
        Inverse(inverse, tolerance);
        return inverse;
    }

    bool Inverse(SimMatrix3& inverse, float tolerance = 1e-06f) const
    {
        inverse[0][0] = m[1][1] * m[2][2] - m[1][2] * m[2][1];
        inverse[0][1] = m[0][2] * m[2][1] - m[0][1] * m[2][2];
        inverse[0][2] = m[0][1] * m[1][2] - m[0][2] * m[1][1];
        inverse[1][0] = m[1][2] * m[2][0] - m[1][0] * m[2][2];
        inverse[1][1] = m[0][0] * m[2][2] - m[0][2] * m[2][0];
        inverse[1][2] = m[0][2] * m[1][0] - m[0][0] * m[1][2];
        inverse[2][0] = m[1][0] * m[2][1] - m[1][1] * m[2][0];
        inverse[2][1] = m[0][1] * m[2][0] - m[0][0] * m[2][1];
        inverse[2][2] = m[0][0] * m[1][1] - m[0][1] * m[1][0];

        const float determinant = m[0][0] * inverse[0][0] +
            m[0][1] * inverse[1][0] + m[0][2] * inverse[2][0];
        if (std::fabs(determinant) <= tolerance)
            return false;

        const float inverse_determinant = 1.0f / determinant;
        for (std::size_t row = 0; row < 3; ++row)
        {
            for (std::size_t column = 0; column < 3; ++column)
                inverse[row][column] *= inverse_determinant;
        }
        return true;
    }

private:
    static SimMatrix3 Zero()
    {
        SimMatrix3 result;
        for (std::size_t row = 0; row < 3; ++row)
        {
            for (std::size_t column = 0; column < 3; ++column)
                result[row][column] = 0.0f;
        }
        return result;
    }

    float m[3][3];
};

inline Vec3 operator*(const SimMatrix3& matrix, const Vec3& vector)
{
    return Vec3(
        matrix[0][0] * vector.x + matrix[0][1] * vector.y + matrix[0][2] * vector.z,
        matrix[1][0] * vector.x + matrix[1][1] * vector.y + matrix[1][2] * vector.z,
        matrix[2][0] * vector.x + matrix[2][1] * vector.y + matrix[2][2] * vector.z);
}

} // namespace RoR

#endif // TL_SOLVER_STANDALONE
