#include "engine_runtime.h"
#include <stdlib.h>
#include <string.h>





typedef void (*EngineRenderThreadWakeFunction)(void* user_data);





// Runtime-only command payloads for marshaling renderer calls to the render thread
typedef enum RenderCommandType
{
    RENDER_COMMAND_CREATE_MESH = 0,
    RENDER_COMMAND_UPDATE_MESH,
    RENDER_COMMAND_DESTROY_MESH,
    RENDER_COMMAND_CREATE_TEXTURE,
    RENDER_COMMAND_DESTROY_TEXTURE,
    RENDER_COMMAND_CREATE_SHADER,
    RENDER_COMMAND_DESTROY_SHADER,
    RENDER_COMMAND_CREATE_MATERIAL,
    RENDER_COMMAND_UPDATE_MATERIAL,
    RENDER_COMMAND_DESTROY_MATERIAL,
    RENDER_COMMAND_CREATE_ENVIRONMENT,
    RENDER_COMMAND_DESTROY_ENVIRONMENT,
    RENDER_COMMAND_RESIZE,
    RENDER_COMMAND_SET_SETTINGS,
    RENDER_COMMAND_GET_SETTINGS,
    RENDER_COMMAND_SET_VSYNC,
    RENDER_COMMAND_GET_PROBE_RESULTS
} RenderCommandType;



typedef struct RenderMeshUpdateCommand
{
    MeshHandle handle;
    const RenderMeshUpdate* update;
} RenderMeshUpdateCommand;


typedef struct RenderMaterialUpdateCommand
{
    MaterialHandle handle;
    const RenderMaterialDesc* desc;
} RenderMaterialUpdateCommand;


typedef struct RenderResizeCommand
{
    uint32_t width;
    uint32_t height;
} RenderResizeCommand;


typedef struct RenderProbeResultsCommand
{
    RenderProbeResult* out;
    uint32_t max_count;
} RenderProbeResultsCommand;





// Runtime-owned synchronization state backing the thread-forwarding Renderer proxy
typedef struct EngineRenderCommandDispatch
{
    Renderer* backend;
    PlatformMutex* mutex;
    PlatformCondition* command_complete;
    EngineRenderThreadWakeFunction wake;
    void* wake_user_data;
    uint64_t render_thread_id;
    RenderCommandType type;
    const void* input;
    void* output;
    bool pending;
    bool stopping;
    uint32_t active_callers;
    RendererSettings cached_settings;
    bool cached_settings_valid;
} EngineRenderCommandDispatch;










static bool EngineRenderCommand_IsOwner(EngineRenderCommandDispatch* dispatch)
{
    if (!dispatch)
        return true;

    Platform_LockMutex(dispatch->mutex);
    bool is_owner = dispatch->render_thread_id == Platform_GetCurrentThreadID();
    Platform_UnlockMutex(dispatch->mutex);
    
    return is_owner;
}










// Forwards one renderer command to the render thread and waits for its result.
// Returns false when called on the owner thread so the proxy invokes the backend directly.
static bool EngineRenderCommand_Dispatch(EngineRenderCommandDispatch* dispatch, RenderCommandType type, const void* input, void* output)
{
    if (!dispatch)
        return false;

    Platform_LockMutex(dispatch->mutex);
    
    // Calls already on the render thread may use the backend vtable directly
    if (dispatch->render_thread_id == Platform_GetCurrentThreadID())
    {
        Platform_UnlockMutex(dispatch->mutex);
        return false;
    }
    
    // Settings reads use the synchronized CPU copy instead of stalling on the backend
    if (type == RENDER_COMMAND_GET_SETTINGS && dispatch->cached_settings_valid)
    {
        *(RendererSettings*)output = dispatch->cached_settings;
        Platform_UnlockMutex(dispatch->mutex);
        return true;
    }
    if (type == RENDER_COMMAND_SET_SETTINGS && input)
    {
        dispatch->cached_settings = *(const RendererSettings*)input;
        dispatch->cached_settings_valid = true;
    }
    
    // Only one borrowed command payload may be pending at a time
    dispatch->active_callers++;
    while (dispatch->pending && !dispatch->stopping)
        Platform_WaitCondition(dispatch->command_complete, dispatch->mutex);
    
    if (dispatch->stopping)
    {
        dispatch->active_callers--;
        Platform_BroadcastCondition(dispatch->command_complete);
        Platform_UnlockMutex(dispatch->mutex);
        return true;
    }
    
    // Publish the command and wake the thread that owns the graphics context
    dispatch->type = type;
    dispatch->input = input;
    dispatch->output = output;
    dispatch->pending = true;
    if (dispatch->wake)
        dispatch->wake(dispatch->wake_user_data);
    
    // Keep the caller blocked so its borrowed input and output pointers remain valid
    while (dispatch->pending && !dispatch->stopping)
        Platform_WaitCondition(dispatch->command_complete, dispatch->mutex);
    
    dispatch->active_callers--;
    Platform_BroadcastCondition(dispatch->command_complete);
    Platform_UnlockMutex(dispatch->mutex);
    
    // A stopping dispatcher consumes the call so wrappers cannot touch a foreign context
    return true;
}










// --- Proxy Renderer V-Table (lives outside engine/render/) ---

static EngineRenderCommandDispatch* Proxy_Dispatch(Renderer* r)
{
    return r ? (EngineRenderCommandDispatch*)r->backend_internal_data : NULL;
}


static void Proxy_Shutdown(Renderer* r)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    if (d && EngineRenderCommand_IsOwner(d))
        Render_Shutdown(d->backend);
}


static void Proxy_Resize(Renderer* r, uint32_t width, uint32_t height)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    if (!d) return;
    RenderResizeCommand cmd = {width, height};
    if (!EngineRenderCommand_Dispatch(d, RENDER_COMMAND_RESIZE, &cmd, NULL))
        Render_Resize(d->backend, width, height);
}


static void Proxy_Present(Renderer* r)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    if (d && EngineRenderCommand_IsOwner(d))
        Render_Present(d->backend);
}


static void Proxy_SetVSync(Renderer* r, bool enabled)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    if (!d) return;
    if (!EngineRenderCommand_Dispatch(d, RENDER_COMMAND_SET_VSYNC, &enabled, NULL))
        Render_SetVSync(d->backend, enabled);
}


static bool Proxy_MakeCurrent(Renderer* r)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    return d ? Render_MakeCurrent(d->backend) : false;
}


static void Proxy_ReleaseCurrent(Renderer* r)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    if (d) Render_ReleaseCurrent(d->backend);
}


static MeshHandle Proxy_CreateMesh(Renderer* r, const RenderMeshDesc* desc)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    MeshHandle result = {0};
    if (!d) return result;
    if (!EngineRenderCommand_Dispatch(d, RENDER_COMMAND_CREATE_MESH, desc, &result))
        result = Render_CreateMesh(d->backend, desc);
    return result;
}


static void Proxy_UpdateMesh(Renderer* r, MeshHandle handle, const RenderMeshUpdate* update)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    if (!d) return;
    RenderMeshUpdateCommand cmd = {handle, update};
    if (!EngineRenderCommand_Dispatch(d, RENDER_COMMAND_UPDATE_MESH, &cmd, NULL))
        Render_UpdateMesh(d->backend, handle, update);
}


static void Proxy_DestroyMesh(Renderer* r, MeshHandle mesh)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    if (!d) return;
    if (!EngineRenderCommand_Dispatch(d, RENDER_COMMAND_DESTROY_MESH, &mesh, NULL))
        Render_DestroyMesh(d->backend, mesh);
}


static TextureHandle Proxy_CreateTexture(Renderer* r, const RenderTextureDesc* desc)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    TextureHandle result = {0};
    if (!d) return result;
    if (!EngineRenderCommand_Dispatch(d, RENDER_COMMAND_CREATE_TEXTURE, desc, &result))
        result = Render_CreateTexture(d->backend, desc);
    return result;
}


static void Proxy_DestroyTexture(Renderer* r, TextureHandle texture)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    if (!d) return;
    if (!EngineRenderCommand_Dispatch(d, RENDER_COMMAND_DESTROY_TEXTURE, &texture, NULL))
        Render_DestroyTexture(d->backend, texture);
}


static ShaderHandle Proxy_CreateShader(Renderer* r, const RenderShaderDesc* desc)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    ShaderHandle result = {0};
    if (!d) return result;
    if (!EngineRenderCommand_Dispatch(d, RENDER_COMMAND_CREATE_SHADER, desc, &result))
        result = Render_CreateShader(d->backend, desc);
    return result;
}


static void Proxy_DestroyShader(Renderer* r, ShaderHandle shader)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    if (!d) return;
    if (!EngineRenderCommand_Dispatch(d, RENDER_COMMAND_DESTROY_SHADER, &shader, NULL))
        Render_DestroyShader(d->backend, shader);
}


static MaterialHandle Proxy_CreateMaterial(Renderer* r, const RenderMaterialDesc* desc)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    MaterialHandle result = {0};
    if (!d) return result;
    if (!EngineRenderCommand_Dispatch(d, RENDER_COMMAND_CREATE_MATERIAL, desc, &result))
        result = Render_CreateMaterial(d->backend, desc);
    return result;
}


static void Proxy_UpdateMaterial(Renderer* r, MaterialHandle handle, const RenderMaterialDesc* desc)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    if (!d) return;
    RenderMaterialUpdateCommand cmd = {handle, desc};
    if (!EngineRenderCommand_Dispatch(d, RENDER_COMMAND_UPDATE_MATERIAL, &cmd, NULL))
        Render_UpdateMaterial(d->backend, handle, desc);
}


static void Proxy_DestroyMaterial(Renderer* r, MaterialHandle handle)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    if (!d) return;
    if (!EngineRenderCommand_Dispatch(d, RENDER_COMMAND_DESTROY_MATERIAL, &handle, NULL))
        Render_DestroyMaterial(d->backend, handle);
}


static EnvironmentMapHandle Proxy_CreateEnvironmentMap(Renderer* r, const RenderEnvironmentMapDesc* desc)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    EnvironmentMapHandle result = {0};
    if (!d) return result;
    if (!EngineRenderCommand_Dispatch(d, RENDER_COMMAND_CREATE_ENVIRONMENT, desc, &result))
        result = Render_CreateEnvironmentMap(d->backend, desc);
    return result;
}


static void Proxy_DestroyEnvironmentMap(Renderer* r, EnvironmentMapHandle handle)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    if (!d) return;
    if (!EngineRenderCommand_Dispatch(d, RENDER_COMMAND_DESTROY_ENVIRONMENT, &handle, NULL))
        Render_DestroyEnvironmentMap(d->backend, handle);
}


static RenderTargetHandle Proxy_CreateRenderTarget(Renderer* r, uint32_t width, uint32_t height)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    RenderTargetHandle invalid = {0};
    return (d && EngineRenderCommand_IsOwner(d)) ? Render_CreateRenderTarget(d->backend, width, height) : invalid;
}


static void Proxy_ResizeRenderTarget(Renderer* r, RenderTargetHandle target, uint32_t width, uint32_t height)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    if (d && EngineRenderCommand_IsOwner(d))
        Render_ResizeRenderTarget(d->backend, target, width, height);
}


static void Proxy_DestroyRenderTarget(Renderer* r, RenderTargetHandle target)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    if (d && EngineRenderCommand_IsOwner(d))
        Render_DestroyRenderTarget(d->backend, target);
}


static uintptr_t Proxy_GetRenderTargetTexture(Renderer* r, RenderTargetHandle target)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    return d ? Render_GetRenderTargetTexture(d->backend, target) : 0;
}


static void Proxy_DrawWorld(Renderer* r, const RenderWorld* world)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    if (d && EngineRenderCommand_IsOwner(d))
        Render_DrawWorld(d->backend, world);
}


static void Proxy_DrawFrame(Renderer* r, const RenderFrame* frame, RenderFrameResult* out_result)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    if (d && EngineRenderCommand_IsOwner(d))
        Render_DrawFrame(d->backend, frame, out_result);
}


static uint32_t Proxy_GetProbeResults(Renderer* r, RenderProbeResult* out, uint32_t max_count)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    uint32_t count = 0;
    if (!d) return 0;
    RenderProbeResultsCommand cmd = {out, max_count};
    if (!EngineRenderCommand_Dispatch(d, RENDER_COMMAND_GET_PROBE_RESULTS, &cmd, &count))
        count = Render_GetProbeResults(d->backend, out, max_count);
    return count;
}


static void Proxy_GetStats(Renderer* r, RenderStats* out)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    if (d) Render_GetStats(d->backend, out);
}


static void Proxy_DrawOverlay(Renderer* r, const OverlayDrawList* list, uint32_t width, uint32_t height)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    if (d && EngineRenderCommand_IsOwner(d))
        Render_DrawOverlay(d->backend, list, width, height);
}


static void Proxy_SetSettings(Renderer* r, const RendererSettings* settings)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    if (!d || !settings) return;
    if (!EngineRenderCommand_Dispatch(d, RENDER_COMMAND_SET_SETTINGS, settings, NULL))
    {
        Render_SetSettings(d->backend, settings);
        Platform_LockMutex(d->mutex);
        d->cached_settings = Render_GetSettings(d->backend);
        d->cached_settings_valid = true;
        Platform_UnlockMutex(d->mutex);
    }
}


static RendererSettings Proxy_GetSettings(Renderer* r)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    RendererSettings result = {0};
    if (!d) return result;
    if (!EngineRenderCommand_Dispatch(d, RENDER_COMMAND_GET_SETTINGS, NULL, &result))
        result = Render_GetSettings(d->backend);
    return result;
}










// Records which platform thread exclusively owns backend rendering calls
static void EngineRenderCommand_SetOwner(EngineRenderCommandDispatch* dispatch, uint64_t thread_id)
{
    if (!dispatch)
        return;

    Platform_LockMutex(dispatch->mutex);
    dispatch->render_thread_id = thread_id;
    Platform_UnlockMutex(dispatch->mutex);
}










// Executes one pending forwarded renderer command directly on the backend
static bool EngineRenderCommand_ProcessPending(EngineRenderCommandDispatch* dispatch)
{
    if (!dispatch || !dispatch->backend)
        return false;

    Renderer* backend = dispatch->backend;

    Platform_LockMutex(dispatch->mutex);
    if (!dispatch->pending)
    {
        Platform_UnlockMutex(dispatch->mutex);
        return false;
    }
    
    RenderCommandType type = dispatch->type;
    const void* input = dispatch->input;
    void* output = dispatch->output;
    bool refresh_settings = type == RENDER_COMMAND_SET_SETTINGS;
    Platform_UnlockMutex(dispatch->mutex);
    
    // Execute directly through the backend vtable; wrapper calls would recurse.
    switch (type)
    {
        case RENDER_COMMAND_CREATE_MESH:
            *(MeshHandle*)output = Render_CreateMesh(backend, (const RenderMeshDesc*)input);
            break;
        case RENDER_COMMAND_UPDATE_MESH:
        {
            const RenderMeshUpdateCommand* command = (const RenderMeshUpdateCommand*)input;
            Render_UpdateMesh(backend, command->handle, command->update);
            break;
        }
        case RENDER_COMMAND_DESTROY_MESH:
            Render_DestroyMesh(backend, *(const MeshHandle*)input);
            break;


        case RENDER_COMMAND_CREATE_TEXTURE:
            *(TextureHandle*)output = Render_CreateTexture(backend, (const RenderTextureDesc*)input);
            break;
        case RENDER_COMMAND_DESTROY_TEXTURE:
            Render_DestroyTexture(backend, *(const TextureHandle*)input);
            break;


        case RENDER_COMMAND_CREATE_SHADER:
            *(ShaderHandle*)output = Render_CreateShader(backend, (const RenderShaderDesc*)input);
            break;
        case RENDER_COMMAND_DESTROY_SHADER:
            Render_DestroyShader(backend, *(const ShaderHandle*)input);
            break;


        case RENDER_COMMAND_CREATE_MATERIAL:
            *(MaterialHandle*)output = Render_CreateMaterial(backend, (const RenderMaterialDesc*)input);
            break;
        case RENDER_COMMAND_UPDATE_MATERIAL:
        {
            const RenderMaterialUpdateCommand* command = (const RenderMaterialUpdateCommand*)input;
            Render_UpdateMaterial(backend, command->handle, command->desc);
            break;
        }
        case RENDER_COMMAND_DESTROY_MATERIAL:
            Render_DestroyMaterial(backend, *(const MaterialHandle*)input);
            break;


        case RENDER_COMMAND_CREATE_ENVIRONMENT:
            *(EnvironmentMapHandle*)output = Render_CreateEnvironmentMap(backend, (const RenderEnvironmentMapDesc*)input);
            break;
        case RENDER_COMMAND_DESTROY_ENVIRONMENT:
            Render_DestroyEnvironmentMap(backend, *(const EnvironmentMapHandle*)input);
            break;


        case RENDER_COMMAND_RESIZE:
        {
            const RenderResizeCommand* command = (const RenderResizeCommand*)input;
            Render_Resize(backend, command->width, command->height);
            break;
        }
        case RENDER_COMMAND_SET_SETTINGS:
            Render_SetSettings(backend, (const RendererSettings*)input);
            break;
        case RENDER_COMMAND_GET_SETTINGS:
            *(RendererSettings*)output = Render_GetSettings(backend);
            break;
        case RENDER_COMMAND_SET_VSYNC:
            Render_SetVSync(backend, *(const bool*)input);
            break;
        case RENDER_COMMAND_GET_PROBE_RESULTS:
        {
            const RenderProbeResultsCommand* command = (const RenderProbeResultsCommand*)input;
            *(uint32_t*)output = Render_GetProbeResults(backend, command->out, command->max_count);
            break;
        }
    }

    Platform_LockMutex(dispatch->mutex);
    if (refresh_settings && backend->GetSettings)
    {
        dispatch->cached_settings = Render_GetSettings(backend);
        dispatch->cached_settings_valid = true;
    }
    
    dispatch->pending = false;
    dispatch->input = NULL;
    dispatch->output = NULL;
    Platform_BroadcastCondition(dispatch->command_complete);
    Platform_UnlockMutex(dispatch->mutex);
    
    return true;
}










// Wakes and drains all blocked callers before the worker shuts down the backend
static void EngineRenderCommand_SignalStopping(EngineRenderCommandDispatch* dispatch)
{
    if (!dispatch)
        return;

    Platform_LockMutex(dispatch->mutex);
    dispatch->stopping = true;
    Platform_BroadcastCondition(dispatch->command_complete);
    while (dispatch->active_callers > 0)
        Platform_WaitCondition(dispatch->command_complete, dispatch->mutex);
    Platform_UnlockMutex(dispatch->mutex);
}










// Destroys the proxy Renderer and its synchronization state (call after the worker has joined)
static void EngineRenderCommand_DestroyProxy(Renderer* proxy)
{
    if (!proxy)
        return;

    EngineRenderCommandDispatch* dispatch = Proxy_Dispatch(proxy);
    if (dispatch)
    {
        EngineRenderCommand_SignalStopping(dispatch);
        Platform_DestroyCondition(dispatch->command_complete);
        Platform_DestroyMutex(dispatch->mutex);
        free(dispatch);
    }

    free(proxy);
}










// Wraps engine->renderer in a thread-forwarding proxy before systems cache the Renderer* pointer
bool EngineRenderThread_WrapRenderer(PrismEngine* engine)
{
    if (!engine || !engine->renderer)
        return false;

    // Already wrapped
    if (engine->render_worker.backend_renderer)
        return true;

    Renderer* backend = engine->renderer;
    Renderer* proxy = (Renderer*)calloc(1, sizeof(Renderer));
    EngineRenderCommandDispatch* dispatch = (EngineRenderCommandDispatch*)calloc(1, sizeof(EngineRenderCommandDispatch));
    if (!proxy || !dispatch)
    {
        free(proxy);
        free(dispatch);
        return false;
    }

    dispatch->backend = backend;
    dispatch->mutex = Platform_CreateMutex();
    dispatch->command_complete = Platform_CreateCondition();
    if (!dispatch->mutex || !dispatch->command_complete)
    {
        if (dispatch->command_complete)
            Platform_DestroyCondition(dispatch->command_complete);
        if (dispatch->mutex)
            Platform_DestroyMutex(dispatch->mutex);
        free(dispatch);
        free(proxy);
        return false;
    }

    // Calling thread owns direct backend access until the render worker takes over
    dispatch->render_thread_id = Platform_GetCurrentThreadID();
    if (backend->GetSettings)
    {
        dispatch->cached_settings = Render_GetSettings(backend);
        dispatch->cached_settings_valid = true;
    }

    proxy->api = backend->api;
    proxy->backend_internal_data = dispatch;

    proxy->Shutdown = Proxy_Shutdown;
    proxy->Resize = Proxy_Resize;
    proxy->Present = Proxy_Present;
    proxy->SetVSync = Proxy_SetVSync;
    proxy->MakeCurrent = backend->MakeCurrent ? Proxy_MakeCurrent : NULL;
    proxy->ReleaseCurrent = backend->ReleaseCurrent ? Proxy_ReleaseCurrent : NULL;

    proxy->CreateMesh = Proxy_CreateMesh;
    proxy->UpdateMesh = Proxy_UpdateMesh;
    proxy->DestroyMesh = Proxy_DestroyMesh;
    proxy->CreateTexture = Proxy_CreateTexture;
    proxy->DestroyTexture = Proxy_DestroyTexture;
    proxy->CreateShader = Proxy_CreateShader;
    proxy->DestroyShader = Proxy_DestroyShader;
    proxy->CreateMaterial = Proxy_CreateMaterial;
    proxy->UpdateMaterial = Proxy_UpdateMaterial;
    proxy->DestroyMaterial = Proxy_DestroyMaterial;
    proxy->CreateEnvironmentMap = Proxy_CreateEnvironmentMap;
    proxy->DestroyEnvironmentMap = Proxy_DestroyEnvironmentMap;
    proxy->CreateRenderTarget = Proxy_CreateRenderTarget;
    proxy->ResizeRenderTarget = Proxy_ResizeRenderTarget;
    proxy->DestroyRenderTarget = Proxy_DestroyRenderTarget;
    proxy->GetRenderTargetTexture = Proxy_GetRenderTargetTexture;

    proxy->DrawWorld = Proxy_DrawWorld;
    proxy->DrawFrame = Proxy_DrawFrame;
    proxy->GetProbeResults = Proxy_GetProbeResults;
    proxy->GetStats = Proxy_GetStats;
    proxy->DrawOverlay = Proxy_DrawOverlay;
    proxy->SetSettings = Proxy_SetSettings;
    proxy->GetSettings = Proxy_GetSettings;

    engine->render_worker.backend_renderer = backend;
    engine->renderer = proxy;
    return true;
}











// Finds the first frame slot in a requested ownership state
static int RenderFrameQueue_FindState(const RenderFrameQueue* queue, RenderFrameSlotState state)
{
    for (uint32_t i = 0; i < 2; i++)
    {
        if (queue->slot_states[i] == state)
            return (int)i;
    }

    return -1;
}










// Finds the newest completed frame for modal redraw requests
static int RenderFrameQueue_FindNewestComplete(const RenderFrameQueue* queue)
{
    int newest = -1;
    for (uint32_t i = 0; i < 2; i++)
    {
        if (queue->slot_states[i] != RENDER_FRAME_SLOT_COMPLETE)
            continue;
        
        if (newest < 0 || queue->buffers[i].frame_id > queue->buffers[newest].frame_id)
            newest = (int)i;
    }

    return newest;
}










// Finds the oldest unapplied completion to preserve result ordering
static int RenderFrameQueue_FindOldestComplete(const RenderFrameQueue* queue)
{
    int oldest = -1;
    for (uint32_t i = 0; i < 2; i++)
    {
        if (queue->slot_states[i] != RENDER_FRAME_SLOT_COMPLETE)
            continue;

        if (oldest < 0 || queue->results[i].frame_id < queue->results[oldest].frame_id)
            oldest = (int)i;
    }

    return oldest;
}










// Initializes the bounded two-slot frame queue
bool RenderFrameQueue_Init(RenderFrameQueue* queue)
{
    if (!queue)
        return false;

    memset(queue, 0, sizeof(RenderFrameQueue));
    queue->mutex = Platform_CreateMutex();
    queue->frame_ready = Platform_CreateCondition();
    queue->slot_changed = Platform_CreateCondition();
    
    if (!queue->mutex || !queue->frame_ready || !queue->slot_changed)
    {
        RenderFrameQueue_Shutdown(queue);
        return false;
    }
    
    queue->slot_states[0] = RENDER_FRAME_SLOT_FREE;
    queue->slot_states[1] = RENDER_FRAME_SLOT_FREE;
    
    return true;
}










// Shuts down a render frame queue after its worker has joined
void RenderFrameQueue_Shutdown(RenderFrameQueue* queue)
{
    if (!queue)
        return;

    RenderFrameQueue_RequestStop(queue);
    RenderFrame_Free(&queue->buffers[0]);
    RenderFrame_Free(&queue->buffers[1]);
    
    if (queue->slot_changed)
        Platform_DestroyCondition(queue->slot_changed);
    if (queue->frame_ready)
        Platform_DestroyCondition(queue->frame_ready);
    if (queue->mutex)
        Platform_DestroyMutex(queue->mutex);
    
    queue->slot_changed = NULL;
    queue->frame_ready = NULL;
    queue->mutex = NULL;
}










// Claims a free slot, blocking to provide bounded back-pressure
RenderFrame* RenderFrameQueue_BeginWrite(RenderFrameQueue* queue)
{
    if (!queue || !queue->mutex)
        return NULL;

    Platform_LockMutex(queue->mutex);
    
    // Wait until the consumer releases one of the two bounded frame slots.
    int slot = RenderFrameQueue_FindState(queue, RENDER_FRAME_SLOT_FREE);
    while (slot < 0 && !queue->stopping)
    {
        Platform_WaitCondition(queue->slot_changed, queue->mutex);
        slot = RenderFrameQueue_FindState(queue, RENDER_FRAME_SLOT_FREE);
    }
    
    if (queue->stopping)
    {
        Platform_UnlockMutex(queue->mutex);
        return NULL;
    }
    
    queue->write_index = (uint32_t)slot;
    queue->slot_states[slot] = RENDER_FRAME_SLOT_WRITING;
    Platform_UnlockMutex(queue->mutex);

    return &queue->buffers[slot];
}










// Publishes the slot currently owned by the producer
bool RenderFrameQueue_CommitWrite(RenderFrameQueue* queue, void* scene_identity)
{
    if (!queue || !queue->mutex)
        return false;

    Platform_LockMutex(queue->mutex);
    uint32_t slot = queue->write_index;
    if (queue->stopping || slot >= 2 || queue->slot_states[slot] != RENDER_FRAME_SLOT_WRITING)
    {
        Platform_UnlockMutex(queue->mutex);
        return false;
    }
    
    queue->scene_identities[slot] = scene_identity;
    queue->slot_states[slot] = RENDER_FRAME_SLOT_READY;
    Platform_SignalCondition(queue->frame_ready);
    Platform_UnlockMutex(queue->mutex);
    
    return true;
}










// Claims the oldest ready frame for the render thread
bool RenderFrameQueue_WaitRead(RenderFrameQueue* queue, uint32_t* slot_index, const RenderFrame** frame, bool* is_redraw, uint32_t* output_width, uint32_t* output_height)
{
    if (!queue || !slot_index || !frame || !is_redraw || !output_width || !output_height || !queue->mutex)
        return false;

    Platform_LockMutex(queue->mutex);
    
    // Prefer newly submitted frames; modal redraws only replay completed data.
    int slot = RenderFrameQueue_FindState(queue, RENDER_FRAME_SLOT_READY);
    int redraw_slot = queue->redraw_requested ? RenderFrameQueue_FindNewestComplete(queue) : -1;
    while (slot < 0 && redraw_slot < 0 && !queue->stopping && !queue->wake_requested)
    {
        Platform_WaitCondition(queue->frame_ready, queue->mutex);
        slot = RenderFrameQueue_FindState(queue, RENDER_FRAME_SLOT_READY);
        redraw_slot = queue->redraw_requested ? RenderFrameQueue_FindNewestComplete(queue) : -1;
    }
    
    if (slot < 0 && redraw_slot >= 0)
    {
        slot = redraw_slot;
        queue->redraw_requested = false;
        *is_redraw = true;
        *output_width = queue->redraw_width;
        *output_height = queue->redraw_height;
    }
    else
    {
        *is_redraw = false;
    }

    if (slot < 0)
    {
        queue->wake_requested = false;
        Platform_UnlockMutex(queue->mutex);
        return false;
    }
    
    // When both slots are ready, preserve frame-id ordering.
    int other = slot == 0 ? 1 : 0;
    if (queue->slot_states[other] == RENDER_FRAME_SLOT_READY && queue->buffers[other].frame_id < queue->buffers[slot].frame_id)
        slot = other;

    queue->slot_states[slot] = RENDER_FRAME_SLOT_RENDERING;
    *slot_index = (uint32_t)slot;
    *frame = &queue->buffers[slot];
    if (!*is_redraw)
    {
        *output_width = queue->buffers[slot].width;
        *output_height = queue->buffers[slot].height;
    }

    Platform_UnlockMutex(queue->mutex);
    
    return true;
}










// Publishes the render result and leaves the frame immutable
void RenderFrameQueue_CompleteRead(RenderFrameQueue* queue, uint32_t slot_index, const RenderFrameResult* result)
{
    if (!queue || !result || slot_index >= 2 || !queue->mutex)
        return;

    Platform_LockMutex(queue->mutex);
    if (queue->slot_states[slot_index] == RENDER_FRAME_SLOT_RENDERING)
    {
        queue->results[slot_index] = *result;
        queue->slot_states[slot_index] = RENDER_FRAME_SLOT_COMPLETE;
        Platform_BroadcastCondition(queue->slot_changed);
        if (queue->redraw_requested)
            Platform_SignalCondition(queue->frame_ready);
    }
    
    Platform_UnlockMutex(queue->mutex);
}










// Claims a completed result for the main thread
bool RenderFrameQueue_AcquireCompleted(RenderFrameQueue* queue, bool wait, uint32_t* slot_index, const RenderFrameResult** result)
{
    if (!queue || !slot_index || !result || !queue->mutex)
        return false;

    Platform_LockMutex(queue->mutex);
    int slot = RenderFrameQueue_FindOldestComplete(queue);
    while (wait && slot < 0 && !queue->stopping)
    {
        Platform_WaitCondition(queue->slot_changed, queue->mutex);
        slot = RenderFrameQueue_FindOldestComplete(queue);
    }
    
    if (slot < 0)
    {
        Platform_UnlockMutex(queue->mutex);
        return false;
    }
    
    queue->slot_states[slot] = RENDER_FRAME_SLOT_APPLYING;
    *slot_index = (uint32_t)slot;
    *result = &queue->results[slot];
    Platform_UnlockMutex(queue->mutex);
    
    return true;
}










// Returns an applied completion slot to the producer
void RenderFrameQueue_ReleaseCompleted(RenderFrameQueue* queue, uint32_t slot_index)
{
    if (!queue || slot_index >= 2 || !queue->mutex)
        return;

    Platform_LockMutex(queue->mutex);
    if (queue->slot_states[slot_index] == RENDER_FRAME_SLOT_APPLYING)
    {
        queue->scene_identities[slot_index] = NULL;
        queue->slot_states[slot_index] = RENDER_FRAME_SLOT_FREE;
        Platform_BroadcastCondition(queue->slot_changed);
    }
    Platform_UnlockMutex(queue->mutex);
}










// Reports whether the producer can begin another snapshot without blocking
bool RenderFrameQueue_HasFreeSlot(RenderFrameQueue* queue)
{
    if (!queue || !queue->mutex)
        return false;

    Platform_LockMutex(queue->mutex);
    bool has_free_slot = RenderFrameQueue_FindState(queue, RENDER_FRAME_SLOT_FREE) >= 0;
    Platform_UnlockMutex(queue->mutex);
    
    return has_free_slot;
}










// Reports whether queue shutdown has been requested
bool RenderFrameQueue_IsStopping(RenderFrameQueue* queue)
{
    if (!queue || !queue->mutex)
        return true;

    Platform_LockMutex(queue->mutex);
    bool stopping = queue->stopping;
    Platform_UnlockMutex(queue->mutex);
    
    return stopping;
}










// Wakes the render thread so it can process non-frame renderer commands
void RenderFrameQueue_Wake(RenderFrameQueue* queue)
{
    if (!queue || !queue->mutex)
        return;

    Platform_LockMutex(queue->mutex);
    queue->wake_requested = true;
    Platform_SignalCondition(queue->frame_ready);
    Platform_UnlockMutex(queue->mutex);
}










// Requests replay of the newest completed snapshot at the latest window size
void RenderFrameQueue_RequestRedraw(RenderFrameQueue* queue, uint32_t width, uint32_t height)
{
    if (!queue || !queue->mutex || width == 0 || height == 0)
        return;

    Platform_LockMutex(queue->mutex);
    queue->redraw_requested = true;
    queue->redraw_width = width;
    queue->redraw_height = height;
    Platform_SignalCondition(queue->frame_ready);
    Platform_UnlockMutex(queue->mutex);
}










// Stops new queue work and wakes every blocked producer or consumer
void RenderFrameQueue_RequestStop(RenderFrameQueue* queue)
{
    if (!queue || !queue->mutex)
        return;

    Platform_LockMutex(queue->mutex);
    queue->stopping = true;
    queue->redraw_requested = false;
    Platform_BroadcastCondition(queue->frame_ready);
    Platform_BroadcastCondition(queue->slot_changed);
    Platform_UnlockMutex(queue->mutex);
}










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

                uint32_t view_width = output_width;
                uint32_t view_height = output_height;

                if (frame->width > 0 && frame->views[i].view.window_width > 0)
                    view_width = (uint32_t)(((uint64_t)frame->views[i].view.window_width * output_width) / frame->width);
                
                if (frame->height > 0 && frame->views[i].view.window_height > 0)
                    view_height = (uint32_t)(((uint64_t)frame->views[i].view.window_height * output_height) / frame->height);
                
                if (view_width == 0) view_width = 1;
                if (view_height == 0) view_height = 1;

                adjusted_views[i].view.window_width = view_width;
                adjusted_views[i].view.window_height = view_height;

                if (adjusted_views[i].field_of_view > 0.0f && adjusted_views[i].near_plane > 0.0f && adjusted_views[i].far_plane > adjusted_views[i].near_plane)
                {
                    float aspect = (float)view_width / (float)view_height;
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
    EngineRenderCommandDispatch* dispatch = Proxy_Dispatch(engine->renderer);

    // Transfer the renderer context to this worker before accepting any work.
    EngineRenderCommand_SetOwner(dispatch, Platform_GetCurrentThreadID());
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
        while (EngineRenderCommand_ProcessPending(dispatch)) { }

        if (RenderFrameQueue_IsStopping(&engine->render_worker.frame_queue))
            break;
    }

    // Wake any waiting callers before tearing down the backend on its owner thread.
    EngineRenderCommand_SignalStopping(dispatch);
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
    
    EngineRenderCommandDispatch* dispatch = Proxy_Dispatch(engine->renderer);
    Platform_LockMutex(dispatch->mutex);
    dispatch->wake = EngineRenderThread_Wake;
    dispatch->wake_user_data = engine;
    Platform_UnlockMutex(dispatch->mutex);
    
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

        EngineRenderCommand_DestroyProxy(engine->renderer);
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