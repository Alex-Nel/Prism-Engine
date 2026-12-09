#include "Platform.hpp"
#include "AssetManager.hpp"
#include "Engine.hpp"


extern "C"
{
    #include "runtime/engine_runtime.h"
    #include "cstring"
}


namespace Prism
{
    // Global Engine instance for the API
    static ::PrismEngine s_engine = {};



    // --- Lifecycle ---

    bool Engine::Init(const std::string& title, uint32_t width, uint32_t height, uint32_t target_fps, GraphicsAPI api, const std::string& icon_path) 
    {
        // Safely cast our C++ enum back to the C backend's enum type
        bool ok = ::Engine_Init(&s_engine, title.c_str(), width, height, target_fps, static_cast<::GraphicsAPI>(api));

        // Point the global asset manager to this engines instance
        Prism::AssetManager::SetGlobalInstance(ok ? ::Engine_GetAssetManager(&s_engine) : nullptr);

        if (ok && !icon_path.empty())
            Platform::SetWindowIcon(icon_path);

        return ok;
    }

    void Engine::Run(Scene& active_scene) 
    {
        ::Engine_SetPreUpdateCallback(&s_engine, &Prism::Input::DispatchCallbacks);
        ::Scene* raw_scene = static_cast<::Scene*>(active_scene.GetRaw());
        ::Engine_SetActiveScene(&s_engine, raw_scene);
        ::Engine_Run(&s_engine);
    }

    void Engine::Shutdown() 
    {
        Prism::ScriptRegistry::Clear();
        ::Engine_Shutdown(&s_engine);
    }



    // --- Utility ---

    void Engine::SetActiveScene(Prism::Scene scene) {
        ::Engine_SetActiveScene(&s_engine, static_cast<::Scene*>(scene.GetRaw()));
    }

    void Engine::CaptureMouse() {
        ::Engine_CaptureMouse(&s_engine);
    }

    void Engine::ReleaseMouse() {
        ::Engine_ReleaseMouse(&s_engine);
    }

    bool Engine::IsMouseCaptured() {
        return ::Engine_IsMouseCaptured(&s_engine);
    }

    void Engine::SetTargetFPS(uint32_t fps) {
        ::Engine_SetTargetFPS(&s_engine, fps);
    }

    uint32_t Engine::GetTargetFPS() {
        return ::Engine_GetTargetFPS(&s_engine);
    }

    void Engine::SetVSync(bool enabled) {
        ::Render_SetVSync(::Engine_GetRenderer(&s_engine), enabled);
    }

    void Engine::SetRendererSettings(const Prism::RendererSettings& settings) {
        ::Renderer* r = ::Engine_GetRenderer(&s_engine);
        ::RendererSettings c_settings;
        std::memset(&c_settings, 0, sizeof(c_settings));
        c_settings.enable_ssao = settings.enable_ssao;
        c_settings.enable_shadows = settings.enable_shadows;
        c_settings.enable_lighting = settings.enable_lighting;
        c_settings.enable_skybox = settings.enable_skybox;
        c_settings.enable_transparency = settings.enable_transparency;
        c_settings.wireframe_mode = settings.wireframe_mode;

        c_settings.shadow_map_resolution = settings.shadow_map_resolution;
        c_settings.resolution_scale = settings.resolution_scale;
        c_settings.gamma = settings.gamma;
        c_settings.exposure = settings.exposure;
        c_settings.max_draw_items = settings.max_draw_items;
        c_settings.max_shadow_cascades = settings.max_shadow_cascades;
        c_settings.max_reflection_probes = settings.max_reflection_probes;
        c_settings.max_active_local_lights = settings.max_active_local_lights;

        ::Render_SetSettings(r, &c_settings);
    }

    Prism::RendererSettings Engine::GetRendererSettings() {
        ::Renderer* r = ::Engine_GetRenderer(&s_engine);
        ::RendererSettings c_settings = ::Render_GetSettings(r);
        Prism::RendererSettings settings;
        settings.enable_ssao = c_settings.enable_ssao;
        settings.enable_shadows = c_settings.enable_shadows;
        settings.enable_lighting = c_settings.enable_lighting;
        settings.enable_skybox = c_settings.enable_skybox;
        settings.enable_transparency = c_settings.enable_transparency;
        settings.wireframe_mode = c_settings.wireframe_mode;

        settings.shadow_map_resolution = c_settings.shadow_map_resolution;
        settings.resolution_scale = c_settings.resolution_scale;
        settings.gamma = c_settings.gamma;
        settings.exposure = c_settings.exposure;
        settings.max_draw_items = c_settings.max_draw_items;
        settings.max_shadow_cascades = c_settings.max_shadow_cascades;
        settings.max_reflection_probes = c_settings.max_reflection_probes;
        settings.max_active_local_lights = c_settings.max_active_local_lights;

        return settings;
    }

    Prism::RenderStats Engine::GetRenderStats() {
        ::RenderStats c_stats = ::Engine_GetRenderStats(&s_engine);
        Prism::RenderStats stats;
        stats.frame_id = c_stats.frame_id;
        stats.gpu_timing_frame_id = c_stats.gpu_timing_frame_id;
        stats.view_count = c_stats.view_count;
        stats.items_submitted = c_stats.items_submitted;
        stats.opaque_items = c_stats.opaque_items;
        stats.transparent_items = c_stats.transparent_items;
        stats.draw_calls = c_stats.draw_calls;
        stats.triangles = c_stats.triangles;
        stats.frustum_culled_items = c_stats.frustum_culled_items;
        stats.local_lights_considered = c_stats.local_lights_considered;
        stats.active_point_lights = c_stats.active_point_lights;
        stats.active_spot_lights = c_stats.active_spot_lights;
        stats.dropped_local_lights = c_stats.dropped_local_lights;
        for (uint32_t i = 0; i < static_cast<uint32_t>(Prism::RenderTimedPass::Count); i++) {
            stats.gpu_time_ms[i] = c_stats.gpu_time_ms[i];
            stats.gpu_time_valid[i] = c_stats.gpu_time_valid[i];
        }
        return stats;
    }



    void* Platform::GetActiveWindow() {
        return ::Engine_GetMainWindow(&s_engine);
    }



    // Hosted engines have no window, so scripts see the viewport size instead
    int Platform::GetWindowWidth() {
        uint32_t width = 0;
        ::Engine_GetOutputSize(&s_engine, &width, nullptr);
        return static_cast<int>(width);
    }

    int Platform::GetWindowHeight() {
        uint32_t height = 0;
        ::Engine_GetOutputSize(&s_engine, nullptr, &height);
        return static_cast<int>(height);
    }





    // --- Manual Loop API ---

    // Makes the given scene active if it isn't already
    static void UseScene(Scene& scene) {
        ::Scene* raw_scene = static_cast<::Scene*>(scene.GetRaw());
        if (raw_scene && raw_scene != s_engine.active_scene)
            ::Engine_SetActiveScene(&s_engine, raw_scene);
    }

    void Engine::Update(Scene& active_scene) {
        UseScene(active_scene);
        ::Engine_Update(&s_engine);
    }

    void Engine::Render(Scene& active_scene) {
        UseScene(active_scene);
        ::Engine_Render(&s_engine);
    }

    bool Engine::IsRunning() {
        return s_engine.is_running;
    }

    void Engine::SetSimulationMode(bool is_simulating) {
        ::Engine_SetSimulationMode(&s_engine, is_simulating);
    }

    void Engine::SetModalCallback(void (*callback)(void*), void* userdata) {
        ::Engine_SetModalCallback(&s_engine, callback, userdata);
    }





    // --- Hosted API ---

    bool Engine::InitHosted(const HostDesc& desc)
    {
        ::EngineHostDesc c_desc;
        std::memset(&c_desc, 0, sizeof(c_desc));
        c_desc.api = ::GRAPHICS_API_OPENGL;
        c_desc.load_proc = desc.gl_get_proc_address;
        c_desc.width = desc.viewport_width;
        c_desc.height = desc.viewport_height;
        c_desc.target_fps = desc.target_fps;
        c_desc.use_internal_ui = desc.use_internal_ui;
        c_desc.engine_assets_root = desc.engine_assets_root.empty() ? nullptr : desc.engine_assets_root.c_str();
        c_desc.set_mouse_capture = desc.set_mouse_capture;
        c_desc.user_data = desc.user_data;

        bool ok = ::Engine_InitHosted(&s_engine, &c_desc);
        
        // Point the global asset manager to this engines instance
        Prism::AssetManager::SetGlobalInstance(ok ? ::Engine_GetAssetManager(&s_engine) : nullptr);
        
        if (ok)
            ::Engine_SetPreUpdateCallback(&s_engine, &Prism::Input::DispatchCallbacks);
        
        return ok;
    }

    void Engine::SetViewportSize(uint32_t width, uint32_t height) {
        ::Engine_SetViewportSize(&s_engine, width, height);
    }

    uintptr_t Engine::GetViewportTexture() {
        return ::Engine_GetOutputTexture(&s_engine);
    }
    
    void Engine::SetCameraOverride(const CameraOverride& camera) {
        ::EngineCameraOverride c_camera;
        c_camera.position = { camera.position.x, camera.position.y, camera.position.z };
        c_camera.rotation = { camera.rotation.x, camera.rotation.y, camera.rotation.z, camera.rotation.w };
        c_camera.fov = camera.fov;
        c_camera.near_z = camera.near_z;
        c_camera.far_z = camera.far_z;
        c_camera.culling_masks = camera.culling_masks;
        ::Engine_SetCameraOverride(&s_engine, &c_camera);
    }

    void Engine::ClearCameraOverride() {
        ::Engine_SetCameraOverride(&s_engine, nullptr);
    }
    
    // Routes a pushed event exactly like a polled one in standalone mode
    static void PushEvent(::Event& e) {
        ::Engine_ProcessEvent(&s_engine, &e);
    }

    void Engine::PushKeyEvent(KeyCode key, bool pressed) {
        ::Event e;
        std::memset(&e, 0, sizeof(e));
        e.type = pressed ? ::EVENT_KEY_PRESSED : ::EVENT_KEY_RELEASED;
        e.key.key = static_cast<::KeyCode>(key);
        PushEvent(e);
    }
    
    void Engine::PushMouseButtonEvent(MouseButton button, bool pressed) {
        ::Event e;
        std::memset(&e, 0, sizeof(e));
        e.type = pressed ? ::EVENT_MOUSE_BUTTON_PRESSED : ::EVENT_MOUSE_BUTTON_RELEASED;
        e.mouse_button.button = static_cast<::MouseButton>(button);
        PushEvent(e);
    }

    void Engine::PushMouseMoveEvent(float x, float y, float dx, float dy) {
        ::Event e;
        std::memset(&e, 0, sizeof(e));
        e.type = ::EVENT_MOUSE_MOVED;
        e.mouse_state.x = x;
        e.mouse_state.y = y;
        e.mouse_state.dx = dx;
        e.mouse_state.dy = dy;
        PushEvent(e);
    }
    
    void Engine::PushMouseScrollEvent(float dx, float dy) {
        ::Event e;
        std::memset(&e, 0, sizeof(e));
        e.type = ::EVENT_MOUSEWHEEL_SCROLLED;
        e.mouse_scroll.delta_x = dx;
        e.mouse_scroll.delta_y = dy;
        PushEvent(e);
    }

    void Engine::PushTextEvent(const char* utf8) {
        if (!utf8)
            return;

        ::Event e;
        std::memset(&e, 0, sizeof(e));
        e.type = ::EVENT_TEXT_INPUT;
        std::strncpy(e.text_input.text, utf8, sizeof(e.text_input.text) - 1);
        PushEvent(e);
    }

    void Engine::PushFocusEvent(bool focused) {
        ::Event e;
        std::memset(&e, 0, sizeof(e));
        e.type = focused ? ::EVENT_WINDOW_FOCUS_GAINED : ::EVENT_WINDOW_FOCUS_LOST;
        PushEvent(e);
    }

}