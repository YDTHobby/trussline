#include "CmdKeyInertia.h"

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

uint32_t NextRandom(uint32_t& state)
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

float SampleStart(void*, float time)
{
    return (time * time + time * 0.5f) * 1000.0f;
}

float SampleStop(void*, float time)
{
    return (time * 0.75f + time * time * 0.25f) * 1000.0f;
}

RoR::InertiaCurve MakeCurve(RoR::InertiaCurve::SampleFn sample)
{
    static int context;
    RoR::InertiaCurve curve;
    curve.context = &context;
    curve.sample = sample;
    return curve;
}

class TestCmdKeyInertia : public RoR::CmdKeyInertia
{
public:
    void Configure(float start_delay, float stop_delay, RoR::InertiaCurve start_curve, RoR::InertiaCurve stop_curve)
    {
        m_start_delay = start_delay;
        m_stop_delay = stop_delay;
        m_start_curve = start_curve;
        m_stop_curve = stop_curve;
    }

    float LastOutput() const { return m_last_output; }
    float Time() const { return m_time; }
};

class TestSimpleInertia : public RoR::SimpleInertia
{
public:
    void Configure(float start_delay, float stop_delay, RoR::InertiaCurve start_curve, RoR::InertiaCurve stop_curve)
    {
        m_start_delay = start_delay;
        m_stop_delay = stop_delay;
        m_start_curve = start_curve;
        m_stop_curve = stop_curve;
    }

    float Time() const { return m_spline_time; }
};

struct CmdReference
{
    float last_output = 0.0f;
    float time = 0.0f;
};

float SampleCommandCurve(float sample_time, RoR::InertiaCurve::SampleFn sample)
{
    sample_time = std::min(sample_time, 1.0f);
    return sample(nullptr, sample_time) * 0.001f;
}

float ReferenceCmdStep(CmdReference& state, float cmd_input, float dt)
{
    float calculated_output = state.last_output;
    const float last_output = state.last_output;
    const float rel_diff = std::fabs(cmd_input) - std::fabs(last_output);
    const float abs_diff = cmd_input - last_output;
    if (std::fabs(abs_diff) < 0.002f)
        state.time = 0.0f;
    state.time += dt;

    const float start_factor = 0.73f * state.time;
    const float stop_factor = 1.31f * state.time;
    if (abs_diff > 0.0f)
    {
        if (rel_diff > 0.0f)
            calculated_output = last_output + SampleCommandCurve(start_factor, &SampleStart);
        if (rel_diff < 0.0f)
            calculated_output = last_output + SampleCommandCurve(stop_factor, &SampleStop);
        if (calculated_output > cmd_input)
            calculated_output = cmd_input;
    }
    if (abs_diff < 0.0f)
    {
        if (rel_diff > 0.0f)
            calculated_output = last_output - SampleCommandCurve(start_factor, &SampleStart);
        if (rel_diff < 0.0f)
            calculated_output = last_output - SampleCommandCurve(stop_factor, &SampleStop);
        if (calculated_output < cmd_input)
            calculated_output = cmd_input;
    }
    state.last_output = calculated_output;
    return calculated_output;
}

struct SimpleReference
{
    float time = 0.0f;
};

float ReferenceSimpleStep(SimpleReference& state, bool input, float dt)
{
    if (input)
    {
        if (state.time < 1.0f)
        {
            state.time += dt / 0.37f;
            if (state.time > 1.0f)
                state.time = 1.0f;
        }
        return SampleStart(nullptr, state.time);
    }

    if (state.time > 0.0f)
    {
        state.time -= dt / 0.91f;
        if (state.time < 0.0f)
            state.time = 0.0f;
    }
    return SampleStop(nullptr, state.time);
}

int Fail(const char* message, int case_index = -1)
{
    if (case_index >= 0)
        std::fprintf(stderr, "command-inertia contract failed at case %d: %s\n", case_index, message);
    else
        std::fprintf(stderr, "command-inertia contract failed: %s\n", message);
    return 1;
}

} // namespace

int main()
{
    const RoR::InertiaCurve start_curve = MakeCurve(&SampleStart);
    const RoR::InertiaCurve stop_curve = MakeCurve(&SampleStop);

    TestCmdKeyInertia missing_curve;
    missing_curve.Configure(0.73f, 1.31f, RoR::InertiaCurve(), stop_curve);
    if (Bits(missing_curve.CalcCmdKeyDelay(-0.625f, 0.25f)) != Bits(-0.625f))
        return Fail("a missing curve must pass input through");
    if (Bits(missing_curve.LastOutput()) != Bits(0.0f) || Bits(missing_curve.Time()) != Bits(0.0f))
        return Fail("a missing curve must not mutate state");

    TestCmdKeyInertia actual;
    actual.Configure(0.73f, 1.31f, start_curve, stop_curve);
    CmdReference expected;
    uint32_t random_state = 0xc011d00du;
    for (int i = 0; i < 100000; ++i)
    {
        const float cmd_input = static_cast<float>(static_cast<int32_t>(NextRandom(random_state) % 2001u) - 1000) * 0.001f;
        const float dt = static_cast<float>((NextRandom(random_state) % 50u) + 1u) * 0.0001f;
        const float expected_output = ReferenceCmdStep(expected, cmd_input, dt);
        const float actual_output = actual.CalcCmdKeyDelay(cmd_input, dt);
        if (Bits(actual_output) != Bits(expected_output))
            return Fail("output differs from the pre-extraction state machine", i);
        if (Bits(actual.LastOutput()) != Bits(expected.last_output))
            return Fail("stored output differs from the pre-extraction state machine", i);
        if (Bits(actual.Time()) != Bits(expected.time))
            return Fail("timer differs from the pre-extraction state machine", i);
    }

    actual.ResetCmdKeyDelay();
    if (Bits(actual.LastOutput()) != Bits(0.0f) || Bits(actual.Time()) != Bits(0.0f))
        return Fail("reset must clear output and timer");

    TestSimpleInertia simple_actual;
    simple_actual.Configure(0.37f, 0.91f, start_curve, stop_curve);
    SimpleReference simple_expected;
    random_state = 0x51a9e37bu;
    for (int i = 0; i < 100000; ++i)
    {
        const bool input = (NextRandom(random_state) & 7u) != 0u;
        const float dt = static_cast<float>((NextRandom(random_state) % 400u) + 1u) * 0.0001f;
        const float expected_output = ReferenceSimpleStep(simple_expected, input, dt);
        const float actual_output = simple_actual.CalcSimpleDelay(input, dt);
        if (Bits(actual_output) != Bits(expected_output))
            return Fail("simple-inertia output differs from the pre-extraction state machine", i);
        if (Bits(simple_actual.Time()) != Bits(simple_expected.time))
            return Fail("simple-inertia timer differs from the pre-extraction state machine", i);
    }

    RoR::SimpleInertia no_simple_curve;
    if (Bits(no_simple_curve.CalcSimpleDelay(false, 0.1f)) != Bits(0.0f))
        return Fail("simple inertia without curves must return the binary input state");

    return 0;
}
