/*
    This source file is part of Rigs of Rods

    Rigs of Rods is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.
*/

#pragma once

#include <chrono>
#include <cstdint>

namespace RoR {

class SimTimer
{
public:
    SimTimer()
    {
        this->reset();
    }

    void reset()
    {
        m_start = Clock::now();
    }

    std::uint64_t getMilliseconds()
    {
        return static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - m_start).count());
    }

private:
    typedef std::chrono::steady_clock Clock;
    Clock::time_point m_start;
};

} // namespace RoR
