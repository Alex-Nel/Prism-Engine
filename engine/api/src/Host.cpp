#include "Host.hpp"
#include "Engine.hpp"
#include "AssetManager.hpp"
#include "EngineInstance.hpp"
#include <cstring>



namespace Prism
{

	// --- Manual Loop ---

    // Makes the given scene active if it isn't already
    static void UseScene(Scene& scene) {
        ::PrismEngine* engine = Internal::GetEngine();
        ::Scene* raw_scene = static_cast<::Scene*>(scene.GetRaw());
        if (raw_scene && raw_scene != engine->active_scene)
            ::Engine_SetActiveScene(engine, raw_scene);
    }
    
    void Host::Update(Scene& active_scene) {
        UseScene(active_scene);
        ::Engine_Update(Internal::GetEngine());
    }
    
    void Host::Render(Scene& active_scene) {
        UseScene(active_scene);
        ::Engine_Render(Internal::GetEngine());
    }
    
    bool Host::IsRunning() {
        return Internal::GetEngine()->is_running;
    }
    
    void Host::SetSimulationMode(bool is_simulating) {
        ::Engine_SetSimulationMode(Internal::GetEngine(), is_simulating);
    }
    
    void Host::SetModalCallback(void (*callback)(void*), void* userdata) {
        ::Engine_SetModalCallback(Internal::GetEngine(), callback, userdata);
    }





    // --- Hosted Engine ---

    bool Host::Init(const HostDesc& desc)
    {
        ::PrismEngine* engine = Internal::GetEngine();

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

        bool ok = ::Engine_InitHosted(engine, &c_desc);
        
        // Point the global asset manager to this engines instance
        Prism::AssetManager::SetGlobalInstance(ok ? ::Engine_GetAssetManager(engine) : nullptr);
        
        if (ok)
            ::Engine_SetPreUpdateCallback(engine, &Prism::Input::DispatchCallbacks);
        
        return ok;
    }

    void Host::Shutdown() {
        Engine::Shutdown();
    }
    
    void Host::SetViewportSize(uint32_t width, uint32_t height) {
        ::Engine_SetViewportSize(Internal::GetEngine(), width, height);
    }

    uintptr_t Host::GetViewportTexture() {
        return ::Engine_GetOutputTexture(Internal::GetEngine());
    }
    
    void Host::SetCameraOverride(const CameraOverride& camera) {
        ::EngineCameraOverride c_camera;
        c_camera.position = { camera.position.x, camera.position.y, camera.position.z };
        c_camera.rotation = { camera.rotation.x, camera.rotation.y, camera.rotation.z, camera.rotation.w };
        c_camera.fov = camera.fov;
        c_camera.near_z = camera.near_z;
        c_camera.far_z = camera.far_z;
        c_camera.culling_masks = camera.culling_masks;
        ::Engine_SetCameraOverride(Internal::GetEngine(), &c_camera);
    }

    void Host::ClearCameraOverride() {
        ::Engine_SetCameraOverride(Internal::GetEngine(), nullptr);
    }





    // --- Hosted Events ---
    
    // Routes a pushed event exactly like a polled one in standalone mode
    static void PushEvent(::Event& e) {
        ::Engine_ProcessEvent(Internal::GetEngine(), &e);
    }
    
    void Host::PushKeyEvent(KeyCode key, bool pressed) {
        ::Event e;
        std::memset(&e, 0, sizeof(e));
        e.type = pressed ? ::EVENT_KEY_PRESSED : ::EVENT_KEY_RELEASED;
        e.key.key = static_cast<::KeyCode>(key);
        PushEvent(e);
    }

    void Host::PushMouseButtonEvent(MouseButton button, bool pressed) {
        ::Event e;
        std::memset(&e, 0, sizeof(e));
        e.type = pressed ? ::EVENT_MOUSE_BUTTON_PRESSED : ::EVENT_MOUSE_BUTTON_RELEASED;
        e.mouse_button.button = static_cast<::MouseButton>(button);
        PushEvent(e);
    }
    
    void Host::PushMouseMoveEvent(float x, float y, float dx, float dy) {
        ::Event e;
        std::memset(&e, 0, sizeof(e));
        e.type = ::EVENT_MOUSE_MOVED;
        e.mouse_state.x = x;
        e.mouse_state.y = y;
        e.mouse_state.dx = dx;
        e.mouse_state.dy = dy;
        PushEvent(e);
    }
    
    void Host::PushMouseScrollEvent(float dx, float dy) {
        ::Event e;
        std::memset(&e, 0, sizeof(e));
        e.type = ::EVENT_MOUSEWHEEL_SCROLLED;
        e.mouse_scroll.delta_x = dx;
        e.mouse_scroll.delta_y = dy;
        PushEvent(e);
    }
    
    void Host::PushTextEvent(const char* utf8) {
        if (!utf8)
            return;

        ::Event e;
        std::memset(&e, 0, sizeof(e));
        e.type = ::EVENT_TEXT_INPUT;
        std::strncpy(e.text_input.text, utf8, sizeof(e.text_input.text) - 1);
        PushEvent(e);
    }
    
    void Host::PushFocusEvent(bool focused) {
        ::Event e;
        std::memset(&e, 0, sizeof(e));
        e.type = focused ? ::EVENT_WINDOW_FOCUS_GAINED : ::EVENT_WINDOW_FOCUS_LOST;
        PushEvent(e);
    }

}