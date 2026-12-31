#include "engine_internal.h"





// Sets the custom callback function
void Engine_SetPreUpdateCallback(PrismEngine* engine, EngineUpdateCallback callback)
{
    if (!engine)
        return;

    engine->modal.pre_update_callback = callback;
}





// Sets a custom function for the modal loop
void Engine_SetModalCallback(PrismEngine* engine, EngineModalCallback callback, void* userdata)
{
    if (!engine)
        return;

    engine->modal.callback = callback;
    engine->modal.userdata = userdata;
}





// Toggles physics and script execution
void Engine_SetSimulationMode(PrismEngine* engine, bool is_simulating)
{
    if (!engine)
        return;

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





// Advances simulation and visual scene state without polling platform events
static void Engine_AdvanceSceneState(PrismEngine* engine, bool update_text_input)
{
    if (engine->is_simulating)
    {
        float fixed_dt = Time_FixedDeltaTime();

        if (fixed_dt > 0.0f)
        {
            while (engine->accumulator >= fixed_dt)
            {
                Scene_FixedUpdate(engine->active_scene);
                engine->accumulator -= fixed_dt;
            }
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
        // Lines face the camera that will draw them, which is the override camera when one is set
        const Vector3* view_position = engine->host.has_camera_override ? &engine->host.camera_override.position : NULL;

        Scene_UpdateTransforms(engine->active_scene);
        Scene_UpdateBoneAttachments(engine->active_scene);
        Scene_UpdateSkinnedMeshBounds(engine->active_scene);
        Scene_UpdateLineRenderers(engine->active_scene, view_position);
        Scene_UpdateTextRenderers(engine->active_scene);
    }

    if (update_text_input)
        Engine_UpdateTextInput(engine);
}





// Advances and submits the engine while a native move or resize loop blocks Engine_Run
void Engine_OnModalEvent(Window* window, void* userdata)
{
    PrismEngine* engine = (PrismEngine*)userdata;
    if (!engine || !window || window != engine->window)
        return;

    uint32_t w = Platform_GetWindowWidth(window);
    uint32_t h = Platform_GetWindowHeight(window);
    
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
    
    // The renderer follows the window size on the next submitted frame
    if (e->type == EVENT_WINDOW_CLOSE)
    {
        engine->is_running = false;
    }
    else if (e->type == EVENT_WINDOW_RESIZE)
    {
        Platform_SetWindowSize(engine->window, e->window_resize.width, e->window_resize.height);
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
    if (!engine || !engine->active_scene)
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
    if (!engine || !engine->active_scene)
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
    if (!engine || !engine->active_scene)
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