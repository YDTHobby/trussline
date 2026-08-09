#include "ApproxMath.h"
#include "InputSourceType.h"
#include "SimAxisAlignedBox.h"
#include "SimReal.h"
#include "SimTimer.h"
#include "VehicleTypes.h"

#include <cstdio>
#include <thread>
#include <type_traits>

namespace {

int Fail(const char* message)
{
    std::fprintf(stderr, "sim value-type contract failed: %s\n", message);
    return 1;
}

} // namespace

int main()
{
    static_assert(static_cast<int>(RoR::InputSourceType::IST_ANY) == 0,
        "InputSourceType values are part of the input boundary");
    static_assert(static_cast<int>(RoR::InputSourceType::IST_DIGITAL) == 1,
        "InputSourceType values are part of the input boundary");
    static_assert(static_cast<int>(RoR::InputSourceType::IST_ANALOG) == 2,
        "InputSourceType values are part of the input boundary");
    static_assert(static_cast<char>(RoR::FlareType::HEADLIGHT) == 'f',
        "FlareType values are serialized");
    static_assert(static_cast<int>(RoR::WheelBraking::FOOT_ONLY) == 4,
        "WheelBraking values are serialized");
    static_assert(static_cast<int>(RoR::ExtCameraMode::INVALID) == -1 &&
        static_cast<int>(RoR::ExtCameraMode::NODE) == 2,
        "ExtCameraMode values are serialized");
    static_assert(static_cast<int>(RoR::WheelPropulsion::BACKWARD) == 2,
        "WheelPropulsion values are serialized");
    static_assert(static_cast<char>(RoR::WheelSide::LEFT) == 'l',
        "WheelSide values are serialized");
    static_assert(std::is_same<RoR::SimReal, float>::value, "SimReal must remain float");

    RoR::Vec3 indexed(4.0f, 5.0f, 6.0f);
    indexed[1] = 7.0f;
    if (indexed[0] != 4.0f || indexed[1] != 7.0f || indexed[2] != 6.0f)
        return Fail("Vec3 indexed component access changed");

    if (bit_cast_to_float(0x3f800000) != 1.0f || bit_cast_to_int(1.0f) != 0x3f800000)
        return Fail("ApproxMath bit-cast contract changed");
    if (sign(-2.0f) != -1.0f || sign(0.0f) != 0.0f || sign(2.0f) != 1.0f)
        return Fail("ApproxMath sign contract changed");

    RoR::SimAxisAlignedBox box;
    if (!box.isNull() || box.contains(RoR::Vec3()))
        return Fail("default box must be null and contain no points");

    box.merge(RoR::Vec3(2.f, -1.f, 4.f));
    box.merge(RoR::Vec3(-3.f, 5.f, 1.f));
    if (!box.isFinite())
        return Fail("merging points must produce a finite box");
    if (box.getMinimum().x != -3.f || box.getMinimum().y != -1.f || box.getMinimum().z != 1.f ||
        box.getMaximum().x != 2.f || box.getMaximum().y != 5.f || box.getMaximum().z != 4.f)
        return Fail("merged extents are incorrect");
    if (!box.contains(RoR::Vec3(-3.f, 5.f, 1.f)))
        return Fail("containment must include boundary points");

    const RoR::SimAxisAlignedBox touching(RoR::Vec3(2.f, 0.f, 2.f), RoR::Vec3(3.f, 1.f, 3.f));
    const RoR::SimAxisAlignedBox separated(RoR::Vec3(2.01f, 0.f, 2.f), RoR::Vec3(3.f, 1.f, 3.f));
    if (!box.intersects(touching) || box.intersects(separated))
        return Fail("intersection must include touching faces and exclude separated boxes");

    RoR::SimAxisAlignedBox infinite;
    infinite.setInfinite();
    if (!infinite.contains(RoR::Vec3(1e20f, -1e20f, 0.f)) || !infinite.intersects(box))
        return Fail("infinite box contract is incorrect");

    RoR::SimAxisAlignedBox merged;
    merged.merge(box);
    if (!merged.isFinite() || merged.getMinimum().x != box.getMinimum().x ||
        merged.getMaximum().z != box.getMaximum().z)
        return Fail("box merge must copy into a null destination");

    RoR::SimTimer timer;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    if (timer.getMilliseconds() < 1)
        return Fail("timer must use elapsed monotonic time");
    timer.reset();
    if (timer.getMilliseconds() > 1000)
        return Fail("timer reset must restart the elapsed interval");

    return 0;
}
