#pragma once

#include <string>
#include <cstdint>
#include "core/Math.hpp"
#include "PrismAPI.hpp"



namespace Prism 
{
    // --- The Object Wrapper ---

    /// Lightweight handle referencing a loaded audio clip (ID `0` is invalid).
    class PRISM_API AudioClip
    {
    private:
        uint32_t m_HandleID;   ///< Backend `AudioClipHandle` ID (0 = invalid).

    public:
        AudioClip(uint32_t id = 0) : m_HandleID(id) {}

        /// Rewinds the clip to frame 0, sets its unclamped `volume` and `loop` flag, and starts playback.
        /// @note Restarts the single instance for this handle; no-op if invalid or uninitialized.
        void Play(float volume = 1.0f, bool loop = false);

        /// Stops playback without rewinding (no-op if invalid or uninitialized).
        void Stop();

        /// Returns whether the clip is active and currently playing (false if invalid or uninitialized).
        bool IsPlaying();

        /// Sets the clip's 3D source position in world space.
        void SetSourcePosition(Prism::Vector3 position);

        /// Sets the clip's 3D attenuation minimum and maximum distances (unvalidated).
        void SetSourceDistances(float min_dist, float max_dist);

        /// Enables or disables 3D spatialization for the clip.
        void SetSpatial(bool is_spatial);
        
        /// Returns the raw backend `AudioClipHandle` ID.
        uint32_t GetID() const { return m_HandleID; }
    };



    // --- Global Audio System ---
    
    /// Global audio mixer and listener controls.
    class PRISM_API Audio 
    {
    public:
        /// Sets the global mixing volume, clamped to `[0.0f, 1.0f]`.
        static void SetMasterVolume(float volume);

        /// Stops all playing clips and rewinds them to frame 0.
        static void StopAll();

        /// Sets the 3D audio listener's position, forward direction, and up vector in world space.
        static void SetListenerPosition(Prism::Vector3 position, Prism::Vector3 forward, Prism::Vector3 up);
    };
}