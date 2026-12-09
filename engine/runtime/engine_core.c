#include "engine_runtime.h"



// Forward declare OnModalEvent function
static void Engine_OnModalEvent(Window* window, void* userdata);

// Forward declare the systems shared by windowed and hosted initialization
static bool Engine_InitSystems(PrismEngine* engine, bool init_ui, bool start_render_thread);





// Creates an immediate UI texture (the font atlas) through the renderer API
static TextureHandle Engine_CreateUITexture(void* user_data, const void* rgba_pixels, uint32_t width, uint32_t height)
{
    RenderTextureDesc desc = {
        .type = RENDER_TEXTURE_2D,
        .format = RENDER_FORMAT_RGBA8,
        .width = width,
        .height = height,
        .min_filter = RENDER_FILTER_LINEAR,
        .mag_filter = RENDER_FILTER_LINEAR,
        .pixels = rgba_pixels
    };

    return Render_CreateTexture((Renderer*)user_data, &desc);
}





// Destroys an immediate UI texture through the renderer API
static void Engine_DestroyUITexture(void* user_data, TextureHandle texture)
{
    Render_DestroyTexture((Renderer*)user_data, texture);
}





// Initializes the immediate UI and connects it to the platform clipboard and renderer textures
static bool Engine_InitializeUI(Renderer* renderer)
{
    if (!renderer || !UI_Init())
    {
        Log_Error("Failed to initialize the immediate UI.");
        return false;
    }

    UI_SetClipboardCallbacks(Platform_SetClipboardText, Platform_GetClipboardText, Platform_FreeClipboardText);
    UI_SetTextureCallbacks(Engine_CreateUITexture, Engine_DestroyUITexture, renderer);

    return true;
}





// Initializes all engine systems
bool Engine_Init(PrismEngine* engine, const char* window_title, uint32_t window_width, uint32_t window_height, uint32_t target_fps, GraphicsAPI api)
{
    engine->target_fps = target_fps;
    engine->window = NULL;
    engine->renderer = NULL;
    engine->active_scene = NULL;
    engine->asset_manager = NULL;
    engine->render_worker.is_ready = false;
    engine->modal.is_active = false;
    engine->modal.update_performed = false;
    engine->is_hosted = false;
    engine->output_target = (RenderTargetHandle){0};
    engine->viewport_width = 0;
    engine->viewport_height = 0;
    engine->host_mouse_captured = false;
    engine->has_camera_override = false;


    if (api != GRAPHICS_API_NONE)
        Render_ConfigurePlatformSurface(api);

    // Platform Init
    engine->window = Platform_Init(window_title, window_width, window_height, api);
    if (!engine->window && api != GRAPHICS_API_NONE)
    {
        Log_Error("Window failed to initialize.\n");
        return false;
    }

    // Register modal event handling for this engine window
    Platform_SetEventWatchCallback(engine->window, Engine_OnModalEvent, engine);

    void* native_window = NULL;
    if (engine->window)
        native_window = Platform_GetNativeWindow(engine->window);
    
    // Render Init
    Renderer* renderer = Render_Init(api, native_window, NULL, window_width, window_height);
    if (!renderer)
    {
        Platform_Shutdown(engine->window);
        Log_Error("Renderer failed to initialize.\n");
        return false;
    }
    engine->renderer = renderer;

    return Engine_InitSystems(engine, true, true);
}





// Initializes the engine inside a host application that owns the window, events, and graphics context
bool Engine_InitHosted(PrismEngine* engine, const EngineHostDesc* desc)
{
    if (!engine || !desc || desc->width == 0 || desc->height == 0)
        return false;

    if (desc->api != GRAPHICS_API_OPENGL || !desc->load_proc)
    {
        Log_Error("Hosted mode requires OpenGL and a host GL loader.");
        return false;
    }
    
    engine->target_fps = desc->target_fps;
    engine->window = NULL;
    engine->renderer = NULL;
    engine->active_scene = NULL;
    engine->asset_manager = NULL;
    engine->render_worker.is_ready = false;
    engine->modal.is_active = false;
    engine->modal.update_performed = false;
    engine->is_hosted = true;
    engine->host = *desc;
    engine->host.engine_assets_root = NULL;
    engine->output_target = (RenderTargetHandle){0};
    engine->viewport_width = desc->width;
    engine->viewport_height = desc->height;
    engine->host_mouse_captured = false;
    engine->has_camera_override = false;

    IO_SetEngineAssetRoot(desc->engine_assets_root);
    
    // The host's context must be current. The renderer loads from it and never owns a surface
    engine->renderer = Render_Init(desc->api, NULL, desc->load_proc, desc->width, desc->height);
    if (!engine->renderer)
    {
        Log_Error("Renderer failed to initialize.\n");
        return false;
    }
    
    // Rendering stays on the host's thread, so no render worker is started
    if (!Engine_InitSystems(engine, desc->use_internal_ui, false))
        return false;
    
    engine->output_target = Render_CreateRenderTarget(engine->renderer, desc->width, desc->height);
    if (engine->output_target.id == 0)
    {
        Log_Error("Failed to create the hosted render target.");
        Engine_Shutdown(engine);
        return false;
    }
    
    return true;
}





// Initializes every system that runs after the renderer exists. Cleans up everything on failure
static bool Engine_InitSystems(PrismEngine* engine, bool init_ui, bool start_render_thread)
{
    Renderer* renderer = engine->renderer;

    // Initialize renderer settings from the backend defaults
    RendererSettings default_settings = Render_GetSettings(engine->renderer);
    default_settings.enable_ssao = false;
    default_settings.gamma = 2.2f;
    Render_SetSettings(engine->renderer, &default_settings);

    // Initialize UI before the graphics context moves to the render thread
    if (init_ui && !Engine_InitializeUI(engine->renderer))
    {
        UI_Shutdown();
        Render_Shutdown(engine->renderer);
        engine->renderer = NULL;
        Platform_Shutdown(engine->window);
        engine->window = NULL;
        return false;
    }

    // Initialize asset manager
    engine->asset_manager = Asset_Init(renderer);
    if (!engine->asset_manager)
    {
        Log_Error("ERROR: Asset Manager failed to initialize.");
        Audio_Shutdown();
        UI_Shutdown();
        Render_Shutdown(engine->renderer);
        engine->renderer = NULL;
        Platform_Shutdown(engine->window);
        engine->window = NULL;
        return false;
    }

    // Core modules init
    Input_Init();
    Audio_Init();
    Time_Init(engine->target_fps, Platform_GetTime, Platform_Delay);

    engine->is_running = true;
    engine->is_simulating = true;
    engine->accumulator = 0.0f;
    engine->modal.is_active = false;
    engine->modal.update_performed = false;
    engine->render_worker.frame_counter = 0;
    engine->render_worker.last_applied_frame = 0;
    engine->pending_resize.width = 0;
    engine->pending_resize.height = 0;
    engine->render_worker.thread = NULL;
    engine->render_worker.start_mutex = NULL;
    engine->render_worker.start_condition = NULL;
    engine->render_worker.is_ready = false;
    engine->render_worker.has_failed = false;

    // Start the frame handoff only after all main-thread renderer setup is complete
    if (!RenderFrameQueue_Init(&engine->render_worker.frame_queue) || (start_render_thread && !EngineRenderThread_Start(engine)))
    {
        Log_Error("Render thread failed to initialize.");
        EngineRenderThread_Stop(engine);
        RenderFrameQueue_Shutdown(&engine->render_worker.frame_queue);
        
        // Free all assets
        Asset_Shutdown(engine->asset_manager);
        engine->asset_manager = NULL;
        
        UI_Shutdown();
        Audio_Shutdown();
        Platform_Shutdown(engine->window);
        
        return false;
    }

    return true;
}





// Shuts down all systems
void Engine_Shutdown(PrismEngine* engine)
{
    if (!engine)
        return;

    Audio_Shutdown();

    // Wake the worker, drain submitted frames, and shutdown GPU state on its owner thread
    EngineRenderThread_Stop(engine);

    // Results are no longer useful during shutdown, but their slots must be released
    uint32_t completed_slot = 0;
    const RenderFrameResult* discarded_result = NULL;
    while (RenderFrameQueue_AcquireCompleted(&engine->render_worker.frame_queue, false, &completed_slot, &discarded_result))
    {
        RenderFrameQueue_ReleaseCompleted(&engine->render_worker.frame_queue, completed_slot);
    }

    // Shutdown the asset manager
    Asset_Shutdown(engine->asset_manager);

    UI_Shutdown();

    RenderFrameQueue_Shutdown(&engine->render_worker.frame_queue);

    Platform_Shutdown(engine->window);
    engine->window = NULL;
}





// Sets the custom callback function
void Engine_SetPreUpdateCallback(PrismEngine* engine, EngineUpdateCallback callback)
{
    engine->modal.pre_update_callback = callback;
}





// Toggles physics and script execution
void Engine_SetSimulationMode(PrismEngine* engine, bool is_simulating)
{
    engine->is_simulating = is_simulating;
}





// Forwards the UI in time
static void Engine_TickRetainedUI(PrismEngine* engine)
{
    uint32_t w = 0;
    uint32_t h = 0;
    Engine_GetOutputSize(engine, &w, &h);
    float mouse_x = 0.0f;
    float mouse_y = 0.0f;
    Input_GetMousePosition(&mouse_x, &mouse_y);

    RetainedUI_PreUpdate(engine->active_scene, w, h, mouse_x, mouse_y, Engine_IsMouseCaptured(engine));
}





// Updates whether the engine should accept text input or not
static void Engine_UpdateTextInput(PrismEngine* engine)
{
    bool wants_text_input = UI_WantsTextInput();

    // The platform already knows if it is accepting text input, so only tell it about changes
    if (wants_text_input == Platform_IsTextInputActive(engine->window))
        return;

    if (wants_text_input)
        Platform_StartTextInput(engine->window);
    else
        Platform_StopTextInput(engine->window);
}





// Records a pending framebuffer resize from the main thread. GPU resources are not touched here.
void Engine_NotifyFramebufferResize(PrismEngine* engine, uint32_t width, uint32_t height)
{
    if (!engine || width == 0 || height == 0)
        return;
    
    engine->pending_resize.width = width;
    engine->pending_resize.height = height;
}





// Applies a pending resize on the render path before GPU work begins.
void Engine_ApplyPendingFramebufferResize(PrismEngine* engine)
{
    if (!engine || !engine->renderer || engine->pending_resize.width == 0 || engine->pending_resize.height == 0)
        return;

    Render_Resize(engine->renderer, engine->pending_resize.width, engine->pending_resize.height);
    engine->pending_resize.width = 0;
    engine->pending_resize.height = 0;
}





// Advances simulation and visual scene state without polling platform events
static void Engine_AdvanceSceneState(PrismEngine* engine, bool update_text_input)
{
    if (engine->is_simulating)
    {
        float fixed_dt = Time_FixedDeltaTime();
        while (engine->accumulator >= fixed_dt)
        {
            Scene_FixedUpdate(engine->active_scene);
            engine->accumulator -= fixed_dt;
        }
    }
    else
    {
        engine->accumulator = 0.0f;
    }

    Engine_TickRetainedUI(engine);
    
    if (engine->is_simulating)
    {
        Scene_Update(engine->active_scene);
    }
    else
    {
        Scene_UpdateTransforms(engine->active_scene);
        Scene_UpdateBoneAttachments(engine->active_scene);
        Scene_UpdateSkinnedMeshBounds(engine->active_scene);
        Scene_UpdateLineRenderers(engine->active_scene, engine->has_camera_override ? &engine->camera_override.position : NULL);
        Scene_UpdateTextRenderers(engine->active_scene);
    }

    if (update_text_input)
        Engine_UpdateTextInput(engine);
}





// Advances and submits the engine while a native move or resize loop blocks Engine_Run
static void Engine_OnModalEvent(Window* window, void* userdata)
{
    PrismEngine* engine = (PrismEngine*)userdata;
    if (!engine || !window || window != engine->window)
        return;

    uint32_t w = Platform_GetWindowWidth(window);
    uint32_t h = Platform_GetWindowHeight(window);
    
    if (w > 0 && h > 0)
        Engine_NotifyFramebufferResize(engine, w, h);

    if (!engine->renderer || !engine->render_worker.is_ready)
        return;

    // Nested watcher calls must never re-enter scene or UI code
    if (engine->modal.is_active || !engine->active_scene || Platform_IsWindowMinimized(engine->window))
    {
        RenderFrameQueue_RequestRedraw(&engine->render_worker.frame_queue, w, h);
        return;
    }

    engine->modal.is_active = true;
    
    // The normal loop is blocked inside the native move/resize loop, so tick here
    Time_Tick();
    engine->accumulator += Time_DeltaTime();
    UI_BeginFrame(w, h, Time_DeltaTime());
    EngineRenderThread_PumpCompletions(engine);
    Engine_AdvanceSceneState(engine, false);
    
    if (engine->modal.callback)
        engine->modal.callback(engine->modal.userdata);
    
    // Submit only when a slot is immediately available; never block the window callback
    if (RenderFrameQueue_HasFreeSlot(&engine->render_worker.frame_queue))
    {
        Engine_RenderScene(engine);
        Scene_ProcessDestroyQueue(engine->active_scene);
    }
    else
    {
        RenderFrameQueue_RequestRedraw(&engine->render_worker.frame_queue, w, h);
    }
    
    engine->modal.update_performed = true;
    engine->modal.is_active = false;
}





void Engine_SetModalCallback(PrismEngine* engine, EngineModalCallback callback, void* userdata)
{
    engine->modal.callback = callback;
    engine->modal.userdata = userdata;
}





// Routes one event to the UI, input, and window state
void Engine_ProcessEvent(PrismEngine* engine, Event* e)
{
    if (!engine || !e)
        return;

    bool ui_handled = false;
    
    if (!Engine_IsMouseCaptured(engine))
        ui_handled = UI_ProcessEvent(e);
    else if (e->type == EVENT_MOUSE_BUTTON_RELEASED || e->type == EVENT_KEY_RELEASED)
        UI_ProcessEvent(e); // The UI saw the press before the capture, so it must see the release or it stays held
    
    if (!ui_handled)
        Input_ProcessEvent(e);
    
    if (e->type == EVENT_WINDOW_CLOSE)
    {
        engine->is_running = false;
    }
    else if (e->type == EVENT_WINDOW_RESIZE)
    {
        Platform_SetWindowSize(engine->window, e->window_resize.width, e->window_resize.height);
        Engine_NotifyFramebufferResize(engine, e->window_resize.width, e->window_resize.height);
    }
    else if (e->type == EVENT_WINDOW_MINIMIZED)
    {
        Platform_SetWindowMinimized(engine->window, true);
    }
    else if (e->type == EVENT_WINDOW_RESTORED)
    {
        Platform_SetWindowMinimized(engine->window, false);
    }
}





// Updates the engines state
void Engine_Update(PrismEngine* engine)
{
    if (!engine->active_scene)
        return;

    Time_Tick();
    engine->accumulator += Time_DeltaTime();

    // A hosted engine shares the process event queue with its host, which pushes events through Engine_ProcessEvent instead
    if (!engine->is_hosted)
    {
        Event e;
        uint32_t engine_window_id = Platform_GetWindowID(engine->window);

        while (Platform_PollEvents(&e))
        {
            if (e.window_id != 0 && e.window_id != engine_window_id)
                continue;
            
            Engine_ProcessEvent(engine, &e);
        }
    }

    // Widgets may be submitted from here until Engine_Render builds the UI draw list
    uint32_t output_width = 0;
    uint32_t output_height = 0;
    Engine_GetOutputSize(engine, &output_width, &output_height);
    UI_BeginFrame(output_width, output_height, Time_DeltaTime());

    // Modal events already advanced this iteration while the native loop was blocking
    if (engine->modal.update_performed)
    {
        engine->modal.update_performed = false;
        Engine_UpdateTextInput(engine);
        return;
    }

    // If the API registered a custom callback, call it
    if (engine->modal.pre_update_callback != NULL)
        engine->modal.pre_update_callback();

    Engine_AdvanceSceneState(engine, true);
}





// Renders everything in a scene including overlays and UI
void Engine_Render(PrismEngine* engine)
{
    if (!engine->active_scene)
        return;

    // Reclaim completed slots before attempting to build another bounded snapshot
    EngineRenderThread_PumpCompletions(engine);
    while (!RenderFrameQueue_HasFreeSlot(&engine->render_worker.frame_queue))
    {
        if (!EngineRenderThread_ApplyOneCompletion(engine, true))
            break;
    }

    // Render the scene if the window is not minimized
    if (!Platform_IsWindowMinimized(engine->window))
    {
        // Build and submit world plus UI snapshots. GPU work happens asynchronously.
        Engine_RenderScene(engine);
    }
    else
    {
        // Do not let immediate UI commands accumulate while rendering is paused.
        OverlayDrawList discarded_ui = {0};
        UI_BuildDrawList(&discarded_ui);
        OverlayDrawList_Free(&discarded_ui);
    }

    // Process destroy queue
    Scene_ProcessDestroyQueue(engine->active_scene);
    
    // Cycle input state
    Input_Update();
}





// Runs the engine, updates and renders the scene
void Engine_Run(PrismEngine* engine)
{
    if (!engine->active_scene)
    {
        Log_Error("Cannot run engine without an active scene");
        return;
    }

    engine->accumulator = 0.0f;

    while (engine->is_running)
    {
        Engine_Update(engine);
        Engine_Render(engine);
    }
}





// *Deprecated* - Use Engine_Run instead
// Continues running the engine. Returns true if it's still running
bool Engine_IsRunning(PrismEngine* engine)
{
    if (!engine->is_running) return false;

    // Advance the engine clock
    Time_Tick();

    // Event Routing Loop
    Event e;
    while (Platform_PollEvents(&e))
    {
        // Feed the input manager
        Input_ProcessEvent(&e);

        // Route structural events to other modules
        switch (e.type)
        {
            case EVENT_WINDOW_CLOSE:
                engine->is_running = false;
                break;
                
            case EVENT_WINDOW_RESIZE:
                Platform_SetWindowSize(engine->window, e.window_resize.width, e.window_resize.height);
                Engine_NotifyFramebufferResize(engine, e.window_resize.width, e.window_resize.height);
                Log_Info("Window resized to: %d, %d\n", e.window_resize.width, e.window_resize.height);
                break;
                
            default:
                break;
        }
    }

    return engine->is_running;
}





// Sets the active scene pointer
void Engine_SetActiveScene(PrismEngine* engine, Scene* active_scene)
{
    if (!active_scene)
    {
        Log_Error("ERROR: Invalid scene");
        return;
    }

    // Scenes created without an asset manager still need one
    if (!active_scene->asset_manager)
        Scene_SetAssetManager(active_scene, engine->asset_manager);
    
    engine->active_scene = active_scene;
}