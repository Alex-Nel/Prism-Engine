#include "engine_runtime.h"



// Get a pointer to the main window
Window* Engine_GetMainWindow(PrismEngine* engine)
{
    return engine->window;
}





// Get a pointer to the main renderer
Renderer* Engine_GetRenderer(PrismEngine* engine)
{
    return engine->renderer;
}





// Get a pointer to this engine's asset manager
AssetManager* Engine_GetAssetManager(PrismEngine* engine)
{
    return engine->asset_manager;
}





// Returns the current stats of the renderer
RenderStats Engine_GetRenderStats(PrismEngine* engine)
{
    RenderStats stats = {0};
    if (engine)
        stats = engine->render_worker.latest_stats;
    
    return stats;
}





// Records a hosted mouse capture change and lets the host apply it to its own window
static void Engine_SetHostMouseCapture(PrismEngine* engine, bool captured)
{
    engine->host_mouse_captured = captured;
    if (engine->host.set_mouse_capture)
        engine->host.set_mouse_capture(captured, engine->host.user_data);
}





// Captures the mouse to the window
void Engine_CaptureMouse(PrismEngine* engine)
{
    if (engine->is_hosted)
    {
        Engine_SetHostMouseCapture(engine, true);
        return;
    }

    Platform_SetRelativeMouseMode(engine->window, true);
}





// Releases the mouse from the window
void Engine_ReleaseMouse(PrismEngine* engine)
{
    if (engine->is_hosted)
    {
        Engine_SetHostMouseCapture(engine, false);
        return;
    }

    Platform_SetRelativeMouseMode(engine->window, false);
    Platform_WarpMouseToMiddle(engine->window);
}





// Returns if the mouse is captured
bool Engine_IsMouseCaptured(PrismEngine* engine)
{
    if (engine->is_hosted)
        return engine->host_mouse_captured;

    return Platform_IsMouseCaptured(engine->window);
}





// Sets the engines target FPS
void Engine_SetTargetFPS(PrismEngine* engine, uint32_t fps)
{
    engine->target_fps = fps;
    Time_SetTargetFPS(fps);
}


// Returns the current target FPS
uint32_t Engine_GetTargetFPS(PrismEngine* engine)
{
    return Time_GetTargetFPS();
}





// Returns the size the engine renders at
void Engine_GetOutputSize(PrismEngine* engine, uint32_t* width, uint32_t* height)
{
    uint32_t w = 0;
    uint32_t h = 0;

    if (engine && engine->is_hosted)
    {
        w = engine->viewport_width;
        h = engine->viewport_height;
    }
    else if (engine)
    {
        w = Platform_GetWindowWidth(engine->window);
        h = Platform_GetWindowHeight(engine->window);
    }

    if (width) *width = w;
    if (height) *height = h;
}





// Sets the hosted viewport size. The render targets follow it on the next rendered frame
void Engine_SetViewportSize(PrismEngine* engine, uint32_t width, uint32_t height)
{
    if (!engine || !engine->is_hosted || width == 0 || height == 0)
        return;

    engine->viewport_width = width;
    engine->viewport_height = height;
}





// Returns the backend-native texture the hosted engine renders into
uintptr_t Engine_GetOutputTexture(PrismEngine* engine)
{
    if (!engine || !engine->renderer)
        return 0;
    
    return Render_GetRenderTargetTexture(engine->renderer, engine->output_target);
}





// Renders from the given camera instead of the scene's cameras. NULL goes back to the scene's cameras
void Engine_SetCameraOverride(PrismEngine* engine, const EngineCameraOverride* camera)
{
    if (!engine)
        return;

    engine->has_camera_override = camera != NULL;
    
    if (camera)
        engine->camera_override = *camera;
}