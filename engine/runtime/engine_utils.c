#include "engine_internal.h"



// Get a pointer to the main window
Window* Engine_GetMainWindow(PrismEngine* engine)
{
    return engine ? engine->window : NULL;
}





// Get a pointer to the main renderer
Renderer* Engine_GetRenderer(PrismEngine* engine)
{
    return engine ? engine->renderer : NULL;
}





// Get a pointer to this engine's asset manager
AssetManager* Engine_GetAssetManager(PrismEngine* engine)
{
    return engine ? engine->asset_manager : NULL;
}





// Returns the current stats of the renderer
RenderStats Engine_GetRenderStats(PrismEngine* engine)
{
    RenderStats stats = {0};
    if (engine)
        stats = engine->render_worker.latest_stats;
    
    return stats;
}





// Captures the mouse to the window
void Engine_CaptureMouse(PrismEngine* engine)
{
    if (!engine)
        return;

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
    if (!engine)
        return;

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
    if (!engine)
        return false;

    if (engine->is_hosted)
        return engine->host.mouse_captured;

    return Platform_IsMouseCaptured(engine->window);
}





// Sets the engines target FPS
void Engine_SetTargetFPS(PrismEngine* engine, uint32_t fps)
{
    if (!engine)
        return;

    engine->target_fps = fps;
    Time_SetTargetFPS(fps);
}


// Returns the current target FPS
uint32_t Engine_GetTargetFPS(PrismEngine* engine)
{
    if (!engine)
        return 0;
    
    return Time_GetTargetFPS();
}





// Returns the size the engine renders at
void Engine_GetOutputSize(PrismEngine* engine, uint32_t* width, uint32_t* height)
{
    uint32_t w = 0;
    uint32_t h = 0;

    if (engine && engine->is_hosted)
    {
        w = engine->host.viewport_width;
        h = engine->host.viewport_height;
    }
    else if (engine)
    {
        w = Platform_GetWindowWidth(engine->window);
        h = Platform_GetWindowHeight(engine->window);
    }

    if (width) *width = w;
    if (height) *height = h;
}