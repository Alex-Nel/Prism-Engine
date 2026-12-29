#ifndef AUDIO_H
#define AUDIO_H

#include <stdint.h>
#include <stdbool.h>
#include "core/math_core.h" // To have Vector3 for 3D audio



/// Opaque handle to a loaded audio clip (`AUDIO_INVALID_HANDLE` = 0).
typedef struct { uint32_t id; } AudioClipHandle;


#define AUDIO_INVALID_HANDLE 0
#define MAX_AUDIO_CLIPS 1024





// --- Core ---

/// Initializes the miniaudio backend and clip pool (idempotent).
/// @return false if allocation or backend initialization fails.
bool Audio_Init(void);

/// Destroys all active clips, shuts down the miniaudio engine, and frees backend state (no-op if uninitialized).
void Audio_Shutdown(void);





// --- Global Controls ---

/// Sets global mixing volume, clamped to `[0.0f, 1.0f]` (no-op if uninitialized).
void Audio_SetMasterVolume(float volume);

/// Stops playback of `clip` without rewinding it (no-op if uninitialized, invalid, or inactive).
void Audio_Stop(AudioClipHandle clip);

/// Stops all currently playing active clips and rewinds them to frame 0 (no-op if uninitialized).
void Audio_StopAll();

/// Returns whether `clip` is active and currently playing (false if uninitialized or invalid).
bool Audio_IsPlaying(AudioClipHandle clip);





// --- Resource Management ---

/// Loads and fully decodes an audio file into memory (`MA_SOUND_FLAG_DECODE`).
/// @return Valid handle, or `{AUDIO_INVALID_HANDLE}` if uninitialized, path is NULL/empty, pool is full (1023 usable slots), or loading fails.
AudioClipHandle Audio_LoadClip(const char* filepath);

/// Uninitializes `clip` and frees its pool slot (no-op if uninitialized, invalid, or inactive).
void Audio_DestroyClip(AudioClipHandle clip);





// --- Playback ---

/// Rewinds `clip` to frame 0, sets its unclamped `volume` and `loop` flag, and starts playback.
/// No-op if uninitialized, invalid, or inactive. Re-playing restarts the single instance for that handle.
void Audio_Play(AudioClipHandle clip, float volume, bool loop);





// --- Listener ---

/// Sets listener 0's position, forward direction, and world-up vector in world space (no-op if uninitialized).
void Audio_SetListenerPosition(Vector3 position, Vector3 forward, Vector3 up);





// --- Source ---

/// Sets a clip's 3D source position in world space (no-op if uninitialized, invalid, or inactive).
void Audio_SetSourcePosition(AudioClipHandle clip, Vector3 position);

/// Sets a clip's 3D attenuation minimum and maximum distances (unvalidated; no-op if uninitialized, invalid, or inactive).
void Audio_SetSourceDistances(AudioClipHandle clip, float min_dist, float max_dist);

/// Enables or disables 3D spatialization for `clip` (no-op if uninitialized, invalid, or inactive).
void Audio_SetSpatial(AudioClipHandle clip, bool is_spatial);





#endif