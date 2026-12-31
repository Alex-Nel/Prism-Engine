#pragma once

#include <cstdint>
#include "PrismAPI.hpp"

namespace Prism
{
    /// Static read/write facade over frame timing and fixed-timestep state.
    class PRISM_API Time
    {
    public:
        Time() = delete;

        /// Returns scaled duration of the previous frame in seconds.
        static float DeltaTime();
        /// Returns the fixed simulation timestep in seconds.
        static float FixedDeltaTime();
        /// Returns unscaled duration of the previous frame in seconds.
        static float UnscaledDeltaTime();
        /// Sets the fixed simulation timestep in seconds.
        static void SetFixedDeltaTime(float fixed_dt);
        /// Sets the multiplier applied to scaled delta and elapsed time.
        static void SetTimeScale(float scale);
        /// Returns the current time scale multiplier.
        static float GetTimeScale();
        /// Returns total scaled elapsed time in seconds.
        static double TimeElapsed();
        /// Returns total unscaled elapsed time in seconds.
        static double UnscaledTimeElapsed();
        /// Returns the total number of frames rendered so far.
        static uint64_t GetFrameCount();
    };
}