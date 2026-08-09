#include "CartesianToTriangleTransform.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

uint32_t Bits(float value)
{
    uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

bool SameBits(const RoR::Vec3& lhs, const RoR::Vec3& rhs)
{
    return Bits(lhs.x) == Bits(rhs.x) && Bits(lhs.y) == Bits(rhs.y) && Bits(lhs.z) == Bits(rhs.z);
}

uint32_t NextRandom(uint32_t& state)
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

float RandomFinite(uint32_t& state)
{
    return static_cast<float>(static_cast<int32_t>(NextRandom(state) % 20001u) - 10000) * 0.01f;
}

struct ReferenceCoord
{
    float alpha;
    float beta;
    float gamma;
    float distance;
};

ReferenceCoord ReferenceTransform(const RoR::Vec3& a, const RoR::Vec3& b, const RoR::Vec3& c, const RoR::Vec3& point)
{
    const RoR::Vec3 u = a - c;
    const RoR::Vec3 v = b - c;
    RoR::Vec3 n = u.crossProduct(v);
    n.normalise();

    const float matrix[3][3] = {
        {u[0], v[0], n[0]},
        {u[1], v[1], n[1]},
        {u[2], v[2], n[2]}};
    float inverse[3][3];
    inverse[0][0] = matrix[1][1] * matrix[2][2] - matrix[1][2] * matrix[2][1];
    inverse[0][1] = matrix[0][2] * matrix[2][1] - matrix[0][1] * matrix[2][2];
    inverse[0][2] = matrix[0][1] * matrix[1][2] - matrix[0][2] * matrix[1][1];
    inverse[1][0] = matrix[1][2] * matrix[2][0] - matrix[1][0] * matrix[2][2];
    inverse[1][1] = matrix[0][0] * matrix[2][2] - matrix[0][2] * matrix[2][0];
    inverse[1][2] = matrix[0][2] * matrix[1][0] - matrix[0][0] * matrix[1][2];
    inverse[2][0] = matrix[1][0] * matrix[2][1] - matrix[1][1] * matrix[2][0];
    inverse[2][1] = matrix[0][1] * matrix[2][0] - matrix[0][0] * matrix[2][1];
    inverse[2][2] = matrix[0][0] * matrix[1][1] - matrix[0][1] * matrix[1][0];
    const float determinant = matrix[0][0] * inverse[0][0] +
        matrix[0][1] * inverse[1][0] + matrix[0][2] * inverse[2][0];
    if (std::fabs(determinant) > 1e-06f)
    {
        const float inverse_determinant = 1.0f / determinant;
        for (int row = 0; row < 3; ++row)
        {
            for (int column = 0; column < 3; ++column)
                inverse[row][column] *= inverse_determinant;
        }
    }

    const RoR::Vec3 offset = point - c;
    const float x = inverse[0][0] * offset.x + inverse[0][1] * offset.y + inverse[0][2] * offset.z;
    const float y = inverse[1][0] * offset.x + inverse[1][1] * offset.y + inverse[1][2] * offset.z;
    const float z = inverse[2][0] * offset.x + inverse[2][1] * offset.y + inverse[2][2] * offset.z;
    return {x, y, 1.0f - x - y, z};
}

int Fail(const char* message, int case_index = -1)
{
    if (case_index >= 0)
        std::fprintf(stderr, "triangle-transform contract failed at case %d: %s\n", case_index, message);
    else
        std::fprintf(stderr, "triangle-transform contract failed: %s\n", message);
    return 1;
}

} // namespace

int main()
{
    const RoR::Vec3 a(1.0f, 0.0f, 0.0f);
    const RoR::Vec3 b(0.0f, 1.0f, 0.0f);
    const RoR::Vec3 c(0.0f, 0.0f, 0.0f);
    const Triangle fixed_triangle(a, b, c);
    if (!SameBits(fixed_triangle.normal(), RoR::Vec3(0.0f, 0.0f, 1.0f)))
        return Fail("axis-aligned normal changed");
    const CartesianToTriangleTransform fixed_transform(fixed_triangle);
    const CartesianToTriangleTransform::TriangleCoord fixed = fixed_transform(RoR::Vec3(0.25f, 0.5f, -2.0f));
    if (Bits(fixed.barycentric.alpha) != Bits(0.25f) ||
        Bits(fixed.barycentric.beta) != Bits(0.5f) ||
        Bits(fixed.barycentric.gamma) != Bits(0.25f) ||
        Bits(fixed.distance) != Bits(-2.0f))
        return Fail("axis-aligned barycentric result changed");

    uint32_t state = 0x7a1a9e53u;
    for (int i = 0; i < 100000; ++i)
    {
        const RoR::Vec3 random_a(RandomFinite(state), RandomFinite(state), RandomFinite(state));
        const RoR::Vec3 random_b(RandomFinite(state), RandomFinite(state), RandomFinite(state));
        const RoR::Vec3 random_c(RandomFinite(state), RandomFinite(state), RandomFinite(state));
        const RoR::Vec3 point(RandomFinite(state), RandomFinite(state), RandomFinite(state));
        const ReferenceCoord expected = ReferenceTransform(random_a, random_b, random_c, point);
        const Triangle triangle(random_a, random_b, random_c);
        const CartesianToTriangleTransform transform(triangle);
        const CartesianToTriangleTransform::TriangleCoord actual = transform(point);
        if (Bits(actual.barycentric.alpha) != Bits(expected.alpha) ||
            Bits(actual.barycentric.beta) != Bits(expected.beta) ||
            Bits(actual.barycentric.gamma) != Bits(expected.gamma) ||
            Bits(actual.distance) != Bits(expected.distance))
            return Fail("barycentric or plane-distance operation order changed", i);
        if (!SameBits(triangle.normal(), triangle.normal()))
            return Fail("cached normal is not stable", i);
    }

    return 0;
}
