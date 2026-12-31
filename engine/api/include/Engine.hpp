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

    /// Graphics backend selected when initializing the engine.
    enum class GraphicsAPI 
    {
        OPENGL,
        VULKAN,
        DIRECTX,
        SOFTWARE,
        NONE
    };



    /// Runtime rendering toggles, quality knobs, and per-view budgets.
    struct RendererSettings
    {
        bool enable_ssao = true;               ///< Enable screen.space ambient occlusion.
        bool enable_shadows = true;            ///< Enable shadow mapping.
        bool enable_lighting = true;           ///< Enable the deferred lighting pass.
        bool enable_skybox = true;             ///< Enable skybox rendering.
        bool enable_transparency = true;       ///< Enable the forward transparent pass.
        bool wireframe_mode = false;           ///< Render opaque geometry in wireframe mode.

        uint32_t shadow_map_resolution = 2048; ///< Directional cascade shadow map size in pixels (e.g. 1024, 2048, 4096).
        float resolution_scale = 1.0f;         ///< Internal render scale; positive values clamp to 0.25-1.0, 0 preserves current.
        float gamma = 2.2f;                    ///< Display gamma.

        float exposure = 1.0f;                 ///< Tone-mapping exposure multiplier.
        uint32_t max_draw_items = 0;
        uint32_t max_shadow_cascades = 0;
        uint32_t max_reflection_probes = 0;
        uint32_t max_active_local_lights = 32; ///< Combined point/spot light budget per view (0 = unlimited).
    };



    /// GPU-timed render pass indices for `RenderStats::gpu_time_ms` and `gpu_time_valid`.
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



    /// Per-frame CPU counters and GPU pass timings from the renderer.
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



    /// Static entry point for standalone engine lifecycle, scene selection, mouse capture, and render settings.
    class PRISM_API Engine
    {
    public:
        // Prevent instantiation
        Engine() = delete;


        // --- Lifecycle ---

        /// Initializes the standalone engine window, renderer, and global `AssetManager`.
        /// @param width Initial window width in pixels.
        /// @param height Initial window height in pixels.
        /// @param icon_path Optional image file path for the window icon (loaded top-down).
        /// @return False if initialization fails.
        static bool Init(const std::string& title, uint32_t width, uint32_t height, uint32_t target_fps = 60, GraphicsAPI api = GraphicsAPI::OPENGL, const std::string& icon_path = "");
        
        /// Installs input callback dispatch, activates `active_scene`, and runs the main loop until exit.
        static void Run(Scene& active_scene);

        /// Clears the `ScriptRegistry` and shuts down the underlying engine instance.
        static void Shutdown();



        // --- Utility ---

        /// Switches the scene updated and rendered by the engine.
        static void SetActiveScene(Prism::Scene scene);

        /// Captures the mouse cursor for relative movement input.
        static void CaptureMouse();

        /// Releases mouse capture and restores normal cursor behavior.
        static void ReleaseMouse();

        /// Returns whether the mouse cursor is currently captured.
        static bool IsMouseCaptured();

        /// Sets the target frame rate cap.
        static void SetTargetFPS(uint32_t fps);

        /// Returns the configured target frame rate cap.
        static uint32_t GetTargetFPS();

        /// Enables or disables vertical sync on the active renderer.
        static void SetVSync(bool enabled);

        /// Applies `settings` to the active renderer.
        static void SetRendererSettings(const RendererSettings& settings);

        /// Returns a copy of the active renderer's current settings.
        static RendererSettings GetRendererSettings();

        /// Returns the latest frame's rendering statistics and GPU timings.
        static RenderStats GetRenderStats();
    };

}