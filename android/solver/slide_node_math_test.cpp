#include "SlideNodeMath.h"

#include <algorithm>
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

RoR::Vec3 ReferenceNearestPoint(const RoR::Vec3& pt1, const RoR::Vec3& pt2, const RoR::Vec3& tp)
{
    const float ax = tp.x - pt1.x;
    const float ay = tp.y - pt1.y;
    const float az = tp.z - pt1.z;
    float bx = pt2.x - pt1.x;
    float by = pt2.y - pt1.y;
    float bz = pt2.z - pt1.z;
    float len = std::sqrt(bx * bx + by * by + bz * bz);

    if (len > 0.0f)
    {
        const float inv_len = 1.0f / len;
        bx *= inv_len;
        by *= inv_len;
        bz *= inv_len;
    }

    len = std::max(0.0f, std::min(ax * bx + ay * by + az * bz, len));
    return RoR::Vec3(pt1.x + bx * len, pt1.y + by * len, pt1.z + bz * len);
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
    return static_cast<float>(static_cast<int32_t>(NextRandom(state) % 200001u) - 100000) * 0.001f;
}

int Fail(const char* message, int case_index = -1)
{
    if (case_index >= 0)
        std::fprintf(stderr, "slide-node math contract failed at case %d: %s\n", case_index, message);
    else
        std::fprintf(stderr, "slide-node math contract failed: %s\n", message);
    return 1;
}

} // namespace

int main()
{
    const RoR::Vec3 endpoint_a(1.0f, 2.0f, 3.0f);
    const RoR::Vec3 endpoint_b(5.0f, 2.0f, 3.0f);
    if (!SameBits(RoR::NearestPointOnLine(endpoint_a, endpoint_b, RoR::Vec3(-2.0f, 7.0f, 3.0f)), endpoint_a))
        return Fail("projection before segment must clamp to first endpoint");
    if (!SameBits(RoR::NearestPointOnLine(endpoint_a, endpoint_b, RoR::Vec3(9.0f, -4.0f, 3.0f)), endpoint_b))
        return Fail("projection after segment must clamp to second endpoint");
    if (!SameBits(RoR::NearestPointOnLine(endpoint_a, endpoint_a, RoR::Vec3(9.0f, -4.0f, 3.0f)), endpoint_a))
        return Fail("zero-length segment must remain at its endpoint");

    uint32_t state = 0x51d3a7c9u;
    for (int i = 0; i < 100000; ++i)
    {
        const RoR::Vec3 pt1(RandomFinite(state), RandomFinite(state), RandomFinite(state));
        const RoR::Vec3 pt2(RandomFinite(state), RandomFinite(state), RandomFinite(state));
        const RoR::Vec3 target(RandomFinite(state), RandomFinite(state), RandomFinite(state));
        const RoR::Vec3 expected = ReferenceNearestPoint(pt1, pt2, target);
        const RoR::Vec3 actual = RoR::NearestPointOnLine(pt1, pt2, target);
        if (!SameBits(actual, expected))
            return Fail("production operation order differs from the pre-extraction expression", i);
    }

    return 0;
}
