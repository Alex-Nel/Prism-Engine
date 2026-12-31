#pragma once

// ==========================================
// Prism Engine - Host API
// ==========================================
// For applications that host the engine loop within themselves.
// Not part of the scripting API (Prism.hpp). Calling these from a script corrupts the frame that runs it.

#include <string>
#include <cstdint>
#include "scene/Scene.hpp"
#include "core/Math.hpp"
#include "core/Input.hpp"
#include "PrismAPI.hpp"





namespace Prism
{

    /// Describes an application that hosts the engine; the host owns the window, events, and OpenGL context.
    struct HostDesc
    {
        void* (*gl_get_proc_address)(const char*) = nullptr;                 ///< Loads GL functions from the host's current context.
        uint32_t viewport_width = 1280;                                      ///< Initial viewport width in pixels.
        uint32_t viewport_height = 720;                                      ///< Initial viewport height in pixels.
        uint32_t target_fps = 0;                                             ///< Target FPS cap (0 lets the host pace frames).
        bool use_internal_ui = false;                                        ///< False when the host drives its own Dear ImGui.
        std::string engine_assets_root;                                      ///< Directory containing assets/shaders. (Empty uses the working directory).
        void (*set_mouse_capture)(bool captured, void* user_data) = nullptr; ///< Called when scripts capture or release the mouse.
        void* user_data = nullptr;
    };



    /// Camera parameters that replace the scene's cameras during rendering without requiring an entity.
    struct CameraOverride
    {
        Vector3 position;
        Quaternion rotation;
        float fov = 60.0f;   ///< Vertical field of view in degrees.
        float near_z = 0.1f;
        float far_z = 1000.0f;
        uint32_t culling_masks = 0xFFFFFFFF;
    };



    /// Host integration API for applications driving the engine loop and viewport externally.
    /// @warning Not part of the scripting API (`Prism.hpp`); calling these from a script corrupts the active frame.
    class PRISM_API Host
    {
    public:
        // Prevent instantiation
        Host() = delete;



        // --- Manual Loop ---
        // Replaces Engine::Run. Works after either Engine::Init or Host::Init
        
        /// Activates `active_scene` if needed and advances one engine update tick.
        static void Update(Scene& active_scene);

        /// Activates `active_scene` if needed and renders one frame.
        static void Render(Scene& active_scene);

        /// Returns whether the engine is currently running.
        static bool IsRunning();

        /// Toggles whether simulation/script updates execute during `Update`.
        static void SetSimulationMode(bool is_simulating);

        /// Registers an optional callback invoked during modal host waits.
        static void SetModalCallback(void (*callback)(void*), void* userdata);
        


        // --- Hosted Engine ---
        // The host's GL context must be current for Init, Update, Render, asset loads, and Shutdown
        
        /// Initializes an OpenGL hosted engine instance and wires up the global `AssetManager` and input dispatch.
        /// @return False if initialization fails.
        static bool Init(const HostDesc& desc);

        /// Clears scripts and shuts down the engine (delegates to `Engine::Shutdown`).
        static void Shutdown();

        /// Resizes the hosted output viewport in pixels.
        static void SetViewportSize(uint32_t width, uint32_t height);

        /// Returns the rendered OpenGL texture name (bottom-up origin; flip V when displaying).
        static uintptr_t GetViewportTexture();

        /// Overrides scene cameras with `camera` until `ClearCameraOverride` is called.
        static void SetCameraOverride(const CameraOverride& camera);

        /// Removes any active camera override so rendering resumes using scene cameras.
        static void ClearCameraOverride();
        


        // --- Hosted Events ---
        // Feeds host events to the engine UI and Input. Mouse coordinates are viewport-local pixels
        
        /// Injects a key press or release event.
        static void PushKeyEvent(KeyCode key, bool pressed);

        /// Injects a mouse button press or release event.
        static void PushMouseButtonEvent(MouseButton button, bool pressed);

        /// Injects a mouse move event with viewport-local position and relative delta in pixels.
        static void PushMouseMoveEvent(float x, float y, float dx, float dy);

        /// Injects a scroll wheel delta event.
        static void PushMouseScrollEvent(float dx, float dy);

        /// Injects UTF-8 text input (no-op if null; truncated to the internal event buffer).
        static void PushTextEvent(const char* utf8);

        /// Injects a window/viewport focus gained or lost event.
        static void PushFocusEvent(bool focused);
    };
    
}