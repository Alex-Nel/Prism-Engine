#include "engine_internal.h"
#include <string.h>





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
    
    memset(engine, 0, sizeof(*engine));
    
    engine->target_fps = desc->target_fps;
    engine->is_hosted = true;
    engine->host.viewport_width = desc->width;
    engine->host.viewport_height = desc->height;
    engine->host.set_mouse_capture = desc->set_mouse_capture;
    engine->host.user_data = desc->user_data;
    
    // The host's context must be current. The renderer loads from it and never owns a surface
    RenderInitDesc render_desc = {
        .api = desc->api,
        .width = desc->width,
        .height = desc->height,
        .log_fn = Engine_RenderLogCallback,
        .log_user_data = NULL,
        .native_window = NULL,
        .gl_load_proc = desc->load_proc
    };
    
    engine->renderer = Render_Init(&render_desc);
    if (!engine->renderer)
    {
        Log_Error("Renderer failed to initialize.\n");
        return false;
    }

    IO_SetEngineAssetRoot(desc->engine_assets_root);
    
    // Rendering stays on the host's thread, so no render worker is started
    if (!Engine_InitSystems(engine, desc->use_internal_ui, false))
        return false;
    
    engine->host.output_target = Render_CreateRenderTarget(engine->renderer, desc->width, desc->height);
    if (engine->host.output_target.id == 0)
    {
        Log_Error("Failed to create the hosted render target.");
        Engine_Shutdown(engine);
        return false;
    }
    
    return true;
}





// Records a hosted mouse capture change and lets the host apply it to its own window
void Engine_SetHostMouseCapture(PrismEngine* engine, bool captured)
{
    if (!engine)
        return;
    
    engine->host.mouse_captured = captured;
    if (engine->host.set_mouse_capture)
        engine->host.set_mouse_capture(captured, engine->host.user_data);
}





// Sets the hosted viewport size. The render targets follow it on the next rendered frame
void Engine_SetViewportSize(PrismEngine* engine, uint32_t width, uint32_t height)
{
    if (!engine || !engine->is_hosted || width == 0 || height == 0)
        return;

    engine->host.viewport_width = width;
    engine->host.viewport_height = height;
}





// Returns the backend-native texture the hosted engine renders into
uintptr_t Engine_GetOutputTexture(PrismEngine* engine)
{
    if (!engine || !engine->is_hosted || !engine->renderer)
        return 0;
    
    return Render_GetRenderTargetTexture(engine->renderer, engine->host.output_target);
}





// Renders from the given camera instead of the scene's cameras. NULL goes back to the scene's cameras
void Engine_SetCameraOverride(PrismEngine* engine, const EngineCameraOverride* camera)
{
    if (!engine || !engine->is_hosted)
        return;
    
    engine->host.has_camera_override = camera != NULL;
    
    if (camera)
        engine->host.camera_override = *camera;
}