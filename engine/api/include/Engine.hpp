#pragma once

#include <string>
#include <cstdint>
#include "scene/Scene.hpp"
#include "scene/ScriptRegistry.hpp"
#include "core/Math.hpp"
#include "core/Input.hpp"
#include "PrismAPI.hpp"



namespace Prism
{

    // Enum for graphics API's
    enum class GraphicsAPI 
    {
        OPENGL,
        VULKAN,
        DIRECTX,
        SOFTWARE,
        NONE
    };



    struct RendererSettings
    {
        bool enable_ssao = true;               // Enable or disable screen space ambient occlusion
        bool enable_shadows = true;            // Enable or disable shadow mapping
        bool enable_lighting = true;           // Enable or disable the deferred lighting pass
        bool enable_skybox = true;             // Enable or disable skybox rendering
        bool enable_transparency = true;       // Enable or disable forward transparent pass
        bool wireframe_mode = false;           // Render opaque geometry in wireframe mode

        uint32_t shadow_map_resolution = 2048;
        float resolution_scale = 1.0f;
        float gamma = 2.2f;

        float exposure = 1.0f;
        uint32_t max_draw_items = 0;
        uint32_t max_shadow_cascades = 0;
        uint32_t max_reflection_probes = 0;
        uint32_t max_active_local_lights = 32;
    };



    enum class RenderTimedPass : uint32_t
    {
        DirectionalShadows = 0,
        SpotShadows,
        PointShadows,
        ReflectionProbes,
        GBuffer,
        SSAO,
        Lighting,
        Transparent,
        Count
    };



    struct RenderStats
    {
        uint64_t frame_id = 0;
        uint64_t gpu_timing_frame_id = 0;
        uint32_t view_count = 0;
        uint32_t items_submitted = 0;
        uint32_t opaque_items = 0;
        uint32_t transparent_items = 0;
        uint32_t draw_calls = 0;
        uint64_t triangles = 0;
        uint32_t frustum_culled_items = 0;
        uint32_t local_lights_considered = 0;
        uint32_t active_point_lights = 0;
        uint32_t active_spot_lights = 0;
        uint32_t dropped_local_lights = 0;
        double gpu_time_ms[static_cast<uint32_t>(RenderTimedPass::Count)] = {};
        bool gpu_time_valid[static_cast<uint32_t>(RenderTimedPass::Count)] = {};
    };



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



    class PRISM_API Engine
    {
    public:
        // Prevent instantiation
        Engine() = delete;


        // --- Lifecycle ---

        static bool Init(const std::string& title, uint32_t width, uint32_t height, uint32_t target_fps = 60, GraphicsAPI api = GraphicsAPI::OPENGL, const std::string& icon_path = "");
        static void Run(Scene& active_scene);
        static void Shutdown();


        // --- Utility ---

        static void SetActiveScene(Prism::Scene scene);
        static void CaptureMouse();
        static void ReleaseMouse();
        static bool IsMouseCaptured();
        static void SetTargetFPS(uint32_t fps);
        static uint32_t GetTargetFPS();
        static void SetVSync(bool enabled);
        static void SetRendererSettings(const RendererSettings& settings);
        static RendererSettings GetRendererSettings();
        static RenderStats GetRenderStats();





        // --- Manual Loop API ---

        static void Update(Scene& active_scene);
        static void Render(Scene& active_scene);
        static bool IsRunning();
        static void SetSimulationMode(bool is_simulating);
        static void SetModalCallback(void (*callback)(void*), void* userdata);





        // --- Hosted API ---

        // The host's GL context must be current for InitHosted, Update, Render, asset loads, and Shutdown
        
        static bool InitHosted(const HostDesc& desc);
        static void SetViewportSize(uint32_t width, uint32_t height);
        static uintptr_t GetViewportTexture(); // GL texture name. Bottom-up, so flip V when displaying it
        static void SetCameraOverride(const CameraOverride& camera);
        static void ClearCameraOverride();
        
        // Feeds host events to the engine UI and Input. Mouse coordinates are viewport-local pixels
        static void PushKeyEvent(KeyCode key, bool pressed);
        static void PushMouseButtonEvent(MouseButton button, bool pressed);
        static void PushMouseMoveEvent(float x, float y, float dx, float dy);
        static void PushMouseScrollEvent(float dx, float dy);
        static void PushTextEvent(const char* utf8);
        static void PushFocusEvent(bool focused);
    };

}