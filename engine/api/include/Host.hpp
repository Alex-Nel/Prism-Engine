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

	// Describes an application that hosts the engine. The host owns the window, events, and OpenGL context
    struct HostDesc
    {
        void* (*gl_get_proc_address)(const char*) = nullptr;                 // Loads GL functions from the host's current context
        uint32_t viewport_width = 1280;                                      // Initial viewport size in pixels
        uint32_t viewport_height = 720;
        uint32_t target_fps = 0;                                             // 0 lets the host pace frames
        bool use_internal_ui = false;                                        // False when the host drives its own Dear ImGui
        std::string engine_assets_root;                                      // Directory containing assets/shaders. Empty uses the working directory
        void (*set_mouse_capture)(bool captured, void* user_data) = nullptr; // Called when scripts capture or release the mouse
        void* user_data = nullptr;
    };



    // A camera that replaces the scene's cameras when rendering, without needing an entity
    struct CameraOverride
    {
        Vector3 position;
        Quaternion rotation;
        float fov = 60.0f;  // Vertical field of view in degrees
        float near_z = 0.1f;
        float far_z = 1000.0f;
        uint32_t culling_masks = 0xFFFFFFFF;
    };



    class PRISM_API Host
    {
    public:
        // Prevent instantiation
        Host() = delete;



        // --- Manual Loop ---
        // Replaces Engine::Run. Works after either Engine::Init or Host::Init
        
        static void Update(Scene& active_scene);
        static void Render(Scene& active_scene);
        static bool IsRunning();
        static void SetSimulationMode(bool is_simulating);
        static void SetModalCallback(void (*callback)(void*), void* userdata);
        


        // --- Hosted Engine ---
        // The host's GL context must be current for Init, Update, Render, asset loads, and Shutdown
        
        static bool Init(const HostDesc& desc);
        static void Shutdown();
        static void SetViewportSize(uint32_t width, uint32_t height);
        static uintptr_t GetViewportTexture(); // GL texture name. Bottom-up, so flip V when displaying it
        static void SetCameraOverride(const CameraOverride& camera);
        static void ClearCameraOverride();
        


        // --- Hosted Events ---
        // Feeds host events to the engine UI and Input. Mouse coordinates are viewport-local pixels
        
        static void PushKeyEvent(KeyCode key, bool pressed);
        static void PushMouseButtonEvent(MouseButton button, bool pressed);
        static void PushMouseMoveEvent(float x, float y, float dx, float dy);
        static void PushMouseScrollEvent(float dx, float dy);
        static void PushTextEvent(const char* utf8);
        static void PushFocusEvent(bool focused);
    };
    
}