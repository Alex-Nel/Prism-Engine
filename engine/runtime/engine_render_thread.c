#include "engine_internal.h"
#include <stdlib.h>
#include <string.h>





// Wakes the render worker when a forwarded renderer command is available
static void EngineRenderThread_Wake(void* user_data)
{
    PrismEngine* engine = (PrismEngine*)user_data;
    if (engine)
        RenderFrameQueue_Wake(&engine->render_worker.frame_queue);
}










// Draws one claimed frame slot into the output and publishes its result
static void EngineRenderThread_ExecuteFrame(PrismEngine* engine, Renderer* renderer, uint32_t slot_index, const RenderFrame* frame, bool is_redraw, uint32_t output_width, uint32_t output_height)
{
    RenderFrameResult result = {0};
    result.frame_id = frame->frame_id;

    if (engine->host.output_target.id != 0)
        Render_ResizeRenderTarget(renderer, engine->host.output_target, output_width, output_height);
    
    if (!is_redraw)
    {
        Render_DrawFrame(renderer, frame, &result);
    }
    else
    {
        // Shallow copy with resized view projections; all other buffers remain immutable.
        RenderFrame resized = *frame;
        resized.width = output_width;
        resized.height = output_height;
        if (output_height > 0)
            resized.camera_aspect = (float)output_width / (float)output_height;

        RenderFrameView stack_views[RENDER_FRAME_MAX_VIEWS];
        RenderFrameView* adjusted_views = stack_views;
        uint32_t view_count = frame->view_count;
        if (view_count > RENDER_FRAME_MAX_VIEWS)
            adjusted_views = (RenderFrameView*)malloc(sizeof(RenderFrameView) * view_count);

        if (adjusted_views)
        {
            for (uint32_t i = 0; i < view_count; i++)
            {
                adjusted_views[i] = frame->views[i];

                const RenderView* src_view = &frame->views[i].view;
                uint32_t vp_x = 0;
                uint32_t vp_y = 0;
                uint32_t vp_w = output_width;
                uint32_t vp_h = output_height;

                if (frame->width > 0 && src_view->viewport_width > 0)
                {
                    uint32_t src_x2 = src_view->viewport_x + src_view->viewport_width;
                    vp_x = (uint32_t)(((uint64_t)src_view->viewport_x * output_width + frame->width / 2) / frame->width);
                    uint32_t vp_x2 = (uint32_t)(((uint64_t)src_x2 * output_width + frame->width / 2) / frame->width);

                    if (vp_x > output_width) vp_x = output_width;
                    if (vp_x2 > output_width) vp_x2 = output_width;
                    
                    vp_w = (vp_x2 > vp_x) ? (vp_x2 - vp_x) : 1;
                }
                else if (frame->width > 0 && src_view->window_width > 0)
                {
                    vp_w = (uint32_t)(((uint64_t)src_view->window_width * output_width) / frame->width);
                    if (vp_w == 0) vp_w = 1;
                }

                if (frame->height > 0 && src_view->viewport_height > 0)
                {
                    uint32_t src_y2 = src_view->viewport_y + src_view->viewport_height;
                    vp_y = (uint32_t)(((uint64_t)src_view->viewport_y * output_height + frame->height / 2) / frame->height);
                    uint32_t vp_y2 = (uint32_t)(((uint64_t)src_y2 * output_height + frame->height / 2) / frame->height);

                    if (vp_y > output_height) vp_y = output_height;
                    if (vp_y2 > output_height) vp_y2 = output_height;
                    
                    vp_h = (vp_y2 > vp_y) ? (vp_y2 - vp_y) : 1;
                }
                else if (frame->height > 0 && src_view->window_height > 0)
                {
                    vp_h = (uint32_t)(((uint64_t)src_view->window_height * output_height) / frame->height);
                    if (vp_h == 0) vp_h = 1;
                }

                adjusted_views[i].view.window_width = output_width;
                adjusted_views[i].view.window_height = output_height;
                adjusted_views[i].view.viewport_x = vp_x;
                adjusted_views[i].view.viewport_y = vp_y;
                adjusted_views[i].view.viewport_width = vp_w;
                adjusted_views[i].view.viewport_height = vp_h;

                if (adjusted_views[i].field_of_view > 0.0f && adjusted_views[i].near_plane > 0.0f && adjusted_views[i].far_plane > adjusted_views[i].near_plane)
                {
                    float aspect = (float)vp_w / (float)vp_h;
                    float fov_radians = adjusted_views[i].field_of_view * (3.14159265358979323846f / 180.0f);
                    adjusted_views[i].view.projection_matrix = Matrix4Perspective(fov_radians, aspect, adjusted_views[i].near_plane, adjusted_views[i].far_plane);
                }
            }

            resized.views = adjusted_views;
            resized.view_count = view_count;
            Render_DrawFrame(renderer, &resized, &result);

            if (adjusted_views != stack_views)
                free(adjusted_views);
        }
        else
        {
            Render_DrawFrame(renderer, frame, &result);
        }
    }
    
    RenderFrameQueue_CompleteRead(&engine->render_worker.frame_queue, slot_index, &result);
}










// Owns the graphics context and consumes submitted frames and renderer commands directly on the backend
static int EngineRenderThread_Main(void* user_data)
{
    PrismEngine* engine = (PrismEngine*)user_data;
    if (!engine || !engine->render_worker.backend_renderer)
        return -1;

    Renderer* backend = engine->render_worker.backend_renderer;
    Renderer* proxy = engine->renderer;

    // Transfer the renderer context to this worker before accepting any work.
    EngineRenderProxy_SetOwner(proxy, Platform_GetCurrentThreadID());
    bool context_ready = Render_MakeCurrent(backend);
    
    Platform_LockMutex(engine->render_worker.start_mutex);
    engine->render_worker.is_ready = context_ready;
    engine->render_worker.has_failed = !context_ready;
    Platform_BroadcastCondition(engine->render_worker.start_condition);
    Platform_UnlockMutex(engine->render_worker.start_mutex);
    
    if (!context_ready)
        return -1;
    
    // Submitted snapshots take priority so resource changes cannot overtake them.
    while (true)
    {
        uint32_t slot_index = 0;
        const RenderFrame* frame = NULL;
        bool is_redraw = false;
        uint32_t output_width = 0;
        uint32_t output_height = 0;

        if (RenderFrameQueue_WaitRead(&engine->render_worker.frame_queue, &slot_index, &frame, &is_redraw, &output_width, &output_height))
        {
            EngineRenderThread_ExecuteFrame(engine, backend, slot_index, frame, is_redraw, output_width, output_height);
            continue;
        }

        // A wake without a frame means a synchronous resource/settings call is waiting.
        while (EngineRenderProxy_ProcessPending(proxy)) { }

        if (RenderFrameQueue_IsStopping(&engine->render_worker.frame_queue))
            break;
    }

    // Wake any waiting callers before tearing down the backend on its owner thread.
    EngineRenderProxy_SignalStopping(proxy);
    Render_Shutdown(backend);
    
    return 0;
}










// Starts the render worker and waits until it owns the graphics context
bool EngineRenderThread_Start(PrismEngine* engine)
{
    if (!engine || !engine->renderer)
        return false;

    if (!EngineRenderThread_WrapRenderer(engine))
        return false;

    engine->render_worker.start_mutex = Platform_CreateMutex();
    engine->render_worker.start_condition = Platform_CreateCondition();
    if (!engine->render_worker.start_mutex || !engine->render_worker.start_condition)
        return false;
    
    EngineRenderProxy_SetWake(engine->renderer, EngineRenderThread_Wake, engine);
    
    Render_ReleaseCurrent(engine->render_worker.backend_renderer);
    engine->render_worker.thread = Platform_CreateThread(EngineRenderThread_Main, "PrismRender", engine);
    if (!engine->render_worker.thread)
        return false;

    // Initialization cannot succeed until MakeCurrent has completed on the worker.
    Platform_LockMutex(engine->render_worker.start_mutex);
    while (!engine->render_worker.is_ready && !engine->render_worker.has_failed)
        Platform_WaitCondition(engine->render_worker.start_condition, engine->render_worker.start_mutex);
    
    bool ready = engine->render_worker.is_ready && !engine->render_worker.has_failed;
    Platform_UnlockMutex(engine->render_worker.start_mutex);
    
    return ready;
}










// Stops and joins the render worker after finishing render-side teardown
void EngineRenderThread_Stop(PrismEngine* engine)
{
    if (!engine)
        return;

    bool worker_owned_renderer = engine->render_worker.is_ready;
    RenderFrameQueue_RequestStop(&engine->render_worker.frame_queue);
    if (engine->render_worker.thread)
    {
        Platform_JoinThread(engine->render_worker.thread, NULL);
        engine->render_worker.thread = NULL;
    }
    
    if (engine->render_worker.backend_renderer)
    {
        Renderer* backend = engine->render_worker.backend_renderer;

        // If startup failed before the worker took ownership, reclaim and destroy on the main thread.
        if (!worker_owned_renderer)
        {
            Render_MakeCurrent(backend);
            Render_Shutdown(backend);
        }

        EngineRenderProxy_Destroy(engine->renderer);
        engine->render_worker.backend_renderer = NULL;
    }
    else if (engine->renderer && !worker_owned_renderer)
    {
        Render_Shutdown(engine->renderer);
    }

    engine->renderer = NULL;
    
    if (engine->render_worker.start_condition)
        Platform_DestroyCondition(engine->render_worker.start_condition);
    if (engine->render_worker.start_mutex)
        Platform_DestroyMutex(engine->render_worker.start_mutex);
    
    engine->render_worker.start_condition = NULL;
    engine->render_worker.start_mutex = NULL;
    engine->render_worker.is_ready = false;
    engine->render_worker.has_failed = false;
}










// Applies one completed render result and releases its frame slot
bool EngineRenderThread_ApplyOneCompletion(PrismEngine* engine, bool wait)
{
    if (!engine)
        return false;

    uint32_t slot_index = 0;
    const RenderFrameResult* result = NULL;
    if (!RenderFrameQueue_AcquireCompleted(&engine->render_worker.frame_queue, wait, &slot_index, &result))
        return false;
    
    Scene* result_scene = (Scene*)engine->render_worker.frame_queue.scene_identities[slot_index];
    if (result_scene && result_scene == engine->active_scene && result->frame_id > engine->render_worker.last_applied_frame)
    {
        Engine_ApplyFrameResults(engine, result_scene, result);
        engine->render_worker.last_applied_frame = result->frame_id;
    }

    RenderFrameQueue_ReleaseCompleted(&engine->render_worker.frame_queue, slot_index);
    
    return true;
}











// Applies every render completion currently available without blocking
void EngineRenderThread_PumpCompletions(PrismEngine* engine)
{
    while (EngineRenderThread_ApplyOneCompletion(engine, false)) { }
}










// Consumes the committed frame on the calling thread, which must own the graphics context
bool EngineRenderThread_RenderInline(PrismEngine* engine)
{
    if (!engine || !engine->renderer)
        return false;

    uint32_t slot_index = 0;
    
    const RenderFrame* frame = NULL;
    bool is_redraw = false;
    
    uint32_t output_width = 0;
    uint32_t output_height = 0;
    
    // Only called right after a commit, so a ready slot exists and this never blocks
    if (!RenderFrameQueue_WaitRead(&engine->render_worker.frame_queue, &slot_index, &frame, &is_redraw, &output_width, &output_height))
        return false;
    
    EngineRenderThread_ExecuteFrame(engine, engine->renderer, slot_index, frame, is_redraw, output_width, output_height);
    return true;
}