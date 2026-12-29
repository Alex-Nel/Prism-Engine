#ifndef CORE_TIME_H
#define CORE_TIME_H

#include <stdint.h>

typedef double (*Time_GetTime)(void);
typedef void (*Time_Delay)(uint32_t ms);



// --- Time Module Lifecycle ---

/// Initializes the time system and platform callbacks, resetting all timers and frame count.
/// Defaults to `fixed_delta_time = 0.02f` s and `time_scale = 1.0f`.
/// @param target_fps Target frame rate cap; 0 disables framerate capping.
/// @param get_time_pf Callback returning monotonic time in seconds (may be NULL, disabling `Time_Tick`).
/// @param delay_pf Callback sleeping for the given milliseconds (may be NULL, disabling sleep-based capping).
void Time_Init(uint32_t target_fps, Time_GetTime get_time_pf, Time_Delay delay_pf);

/// Advances frame timing by one loop iteration, sleeping if running faster than the target FPS.
/// Call once at the start of each main loop iteration.
/// @note No-op if `get_time_pf` is NULL. Clamps frame delta to 0.1 s to prevent spiral of death.
void Time_Tick();





// --- Functions for getting time values at runtime ---

/// Returns the scaled time elapsed between the current and previous frame in seconds.
float Time_DeltaTime();

/// Returns the fixed update interval in seconds.
float Time_FixedDeltaTime();

/// Returns the real time elapsed between frames in seconds, ignoring time scale (still clamped to 0.1 s).
float Time_UnscaledDeltaTime();

/// Returns the current time scale multiplier.
float Time_GetTimeScale();





// --- Functions for getting and setting the target FPS ---

/// Sets the target framerate cap (0 for uncapped).
void Time_SetTargetFPS(uint32_t target_fps);

/// Returns the target framerate cap (0 means uncapped).
uint32_t Time_GetTargetFPS();





// --- Functions for setting the time scale and delta time ---

/// Sets the delta time scale multiplier.
void Time_SetTimeScale(float scale);

/// Sets the fixed update interval in seconds (unvalidated).
void Time_SetFixedDeltaTime(float fixed_dt);





// --- Functions for getting precise time trackers ---

/// Returns accumulated scaled elapsed time in seconds (sum of clamped frame deltas).
double Time_TimeElapsed();

/// Returns accumulated unscaled elapsed time in seconds (sum of clamped frame deltas).
double Time_UnscaledTimeElapsed();

/// Returns the total number of frames ticked.
uint64_t Time_GetFrameCount();





#endif // CORE_TIME_H