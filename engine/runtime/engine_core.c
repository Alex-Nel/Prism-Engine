#include "engine_internal.h"
#include <string.h>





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





// Applies the engine's renderer defaults over the backend defaults
static void Engine_ApplyDefaultRenderSettings(PrismEngine* engine)
{
    RendererSettings default_settings = Render_GetSettings(engine->renderer);
    default_settings.enable_ssao = true;
    default_settings.gamma = 2.2f;
    Render_SetSettings(engine->renderer, &default_settings);
}





// Initializes the immediate UI and connects it to the platform clipboard and renderer textures
static bool Engine_InitUI(PrismEngine* engine)
{
    if (!UI_Init())
    {
        Log_Error("Failed to initialize the immediate UI.");
        return false;
    }

    UI_SetClipboardCallbacks(Platform_SetClipboardText, Platform_GetClipboardText, Platform_FreeClipboardText);
    UI_SetTextureCallbacks(Engine_CreateUITexture, Engine_DestroyUITexture, engine->renderer);

    return true;
}





// Initializes the asset manager
static bool Engine_InitAssets(PrismEngine* engine)
{
    engine->asset_manager = Asset_Init(engine->renderer);
    if (!engine->asset_manager)
    {
        Log_Error("ERROR: Asset Manager failed to initialize.");
        return false;
    }

    return true;
}





// Initializes input, audio, and time
static void Engine_InitCoreModules(PrismEngine* engine)
{
    Input_Init();
    Audio_Init();
    Time_Init(engine->target_fps, Platform_GetTime, Platform_Delay);
}





// Creates the frame queue, and the render worker that takes over the graphics context when requested
static bool Engine_InitFrameHandoff(PrismEngine* engine, bool start_render_thread)
{
    if (!RenderFrameQueue_Init(&engine->render_worker.frame_queue) || (start_render_thread && !EngineRenderThread_Start(engine)))
    {
        Log_Error("Render thread failed to initialize.");
        return false;
    }

    return true;
}





// Initializes every system that runs after the renderer exists. Shuts the engine down on failure
bool Engine_InitSystems(PrismEngine* engine, bool init_ui, bool start_render_thread)
{
    // Wrap the backend before UI/AssetManager cache engine->renderer so all callers share the proxy
    if (start_render_thread && !EngineRenderThread_WrapRenderer(engine))
    {
        Log_Error("Failed to initialize render command proxy.");
        Engine_Shutdown(engine);
        return false;
    }
    
    Engine_ApplyDefaultRenderSettings(engine);

    // UI must be initialized before the graphics context moves to the render thread
    if ((init_ui && !Engine_InitUI(engine)) || !Engine_InitAssets(engine))
    {
        Engine_Shutdown(engine);
        return false;
    }
    
    Engine_InitCoreModules(engine);

    engine->is_running = true;
    engine->is_simulating = true;

    // Start the frame handoff only after all main-thread renderer setup is complete
    if (!Engine_InitFrameHandoff(engine, start_render_thread))
    {        
        Engine_Shutdown(engine);
        return false;
    }
    
    return true;
}





// Forwards renderer log callbacks into core logging
void Engine_RenderLogCallback(void* user_data, RenderLogLevel level, const char* message)
{
    (void)user_data;

    switch (level)
    {
        case RENDER_LOG_WARN:
            Log_Warning("%s", message);
            break;
        case RENDER_LOG_ERROR:
            Log_Error("%s", message);
            break;
        case RENDER_LOG_INFO:
        default:
            Log_Info("%s", message);
            break;
    }
}





// Applies API-specific window/surface attributes before Platform_Init creates the window
static void Engine_ConfigurePlatformSurface(GraphicsAPI api)
{
    switch (api)
    {
        case GRAPHICS_API_OPENGL:
            Platform_SetGLAttribute(GRAPHICS_GL_ATTR_CONTEXT_MAJOR_VERSION, 3);
            Platform_SetGLAttribute(GRAPHICS_GL_ATTR_CONTEXT_MINOR_VERSION, 3);
            Platform_SetGLAttribute(GRAPHICS_GL_ATTR_CONTEXT_PROFILE_MASK, GRAPHICS_GL_PROFILE_CORE);
            Platform_SetGLAttribute(GRAPHICS_GL_ATTR_DOUBLEBUFFER, 1);
            Platform_SetGLAttribute(GRAPHICS_GL_ATTR_DEPTH_SIZE, 24);
            break;
        case GRAPHICS_API_VULKAN:
        case GRAPHICS_API_DIRECTX:
        case GRAPHICS_API_SOFTWARE:
        case GRAPHICS_API_NONE:
        default:
            break;
    }
}





// Initializes all engine systems
bool Engine_Init(PrismEngine* engine, const char* window_title, uint32_t window_width, uint32_t window_height, uint32_t target_fps, GraphicsAPI api)
{
    if (!engine)
        return false;

    memset(engine, 0, sizeof(*engine));
    engine->target_fps = target_fps;

    if (api != GRAPHICS_API_NONE)
        Engine_ConfigurePlatformSurface(api);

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

    RenderGLSurfaceOps gl_surface_ops = {
        .create_context = Platform_GL_CreateContext,
        .destroy_context = Platform_GL_DestroyContext,
        .make_current = Platform_GL_MakeCurrent,
        .release_current = Platform_GL_ReleaseCurrent,
        .swap_buffers = Platform_GL_SwapBuffers,
        .set_swap_interval = Platform_GL_SetSwapInterval,
        .get_proc_address = Platform_GL_GetProcAddress
    };

    // Render Init
    RenderInitDesc render_desc = {
        .api = api,
        .width = window_width,
        .height = window_height,
        .log_fn = Engine_RenderLogCallback,
        .log_user_data = NULL,
        .native_window = native_window,
        .gl_surface = (api == GRAPHICS_API_OPENGL && native_window) ? &gl_surface_ops : NULL,
        .gl_load_proc = NULL
    };
    
    engine->renderer = Render_Init(&render_desc);
    if (!engine->renderer)
    {
        Log_Error("Renderer failed to initialize.\n");
        Engine_Shutdown(engine);
        return false;
    }

    return Engine_InitSystems(engine, true, true);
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
    engine->asset_manager = NULL;

    UI_Shutdown();

    RenderFrameQueue_Shutdown(&engine->render_worker.frame_queue);

    Platform_Shutdown(engine->window);
    engine->window = NULL;
}





// Sets the active scene pointer
void Engine_SetActiveScene(PrismEngine* engine, Scene* active_scene)
{
    if (!engine || !active_scene)
    {
        Log_Error("ERROR: Invalid scene");
        return;
    }

    // Scenes created without an asset manager still need one
    if (!active_scene->asset_manager)
        Scene_SetAssetManager(active_scene, engine->asset_manager);
    
    engine->active_scene = active_scene;
}