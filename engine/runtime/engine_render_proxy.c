#include "engine_internal.h"
#include <stdlib.h>
#include <string.h>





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
    RENDER_COMMAND_SET_SETTINGS,
    RENDER_COMMAND_GET_SETTINGS,
    RENDER_COMMAND_SET_VSYNC,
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


// Runtime-owned synchronization state backing the thread-forwarding Renderer proxy
typedef struct EngineRenderCommandDispatch
{
    Renderer* backend;
    PlatformMutex* mutex;
    PlatformCondition* command_complete;
    EngineRenderProxyWakeFunction wake;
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










static EngineRenderCommandDispatch* Proxy_Dispatch(Renderer* r)
{
    return r ? (EngineRenderCommandDispatch*)r->backend_internal_data : NULL;
}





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

    if (type == RENDER_COMMAND_SET_SETTINGS && input)
    {
        dispatch->cached_settings = *(const RendererSettings*)input;
        dispatch->cached_settings_valid = true;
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


static void Proxy_Shutdown(Renderer* r)
{
    EngineRenderCommandDispatch* d = Proxy_Dispatch(r);
    if (d && EngineRenderCommand_IsOwner(d))
        Render_Shutdown(d->backend);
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










// --- Proxy Lifecycle & Dispatch Control ---

void EngineRenderProxy_SetWake(Renderer* proxy, EngineRenderProxyWakeFunction wake, void* wake_user_data)
{
    EngineRenderCommandDispatch* dispatch = Proxy_Dispatch(proxy);
    if (!dispatch)
        return;

    Platform_LockMutex(dispatch->mutex);
    dispatch->wake = wake;
    dispatch->wake_user_data = wake_user_data;
    Platform_UnlockMutex(dispatch->mutex);
}





void EngineRenderProxy_SetOwner(Renderer* proxy, uint64_t thread_id)
{
    EngineRenderCommandDispatch* dispatch = Proxy_Dispatch(proxy);
    if (!dispatch)
        return;

    Platform_LockMutex(dispatch->mutex);
    dispatch->render_thread_id = thread_id;
    Platform_UnlockMutex(dispatch->mutex);
}





// Executes one pending forwarded renderer command directly on the backend
bool EngineRenderProxy_ProcessPending(Renderer* proxy)
{
	EngineRenderCommandDispatch* dispatch = Proxy_Dispatch(proxy);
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


        case RENDER_COMMAND_SET_SETTINGS:
            Render_SetSettings(backend, (const RendererSettings*)input);
            break;
        case RENDER_COMMAND_GET_SETTINGS:
            *(RendererSettings*)output = Render_GetSettings(backend);
            break;
        case RENDER_COMMAND_SET_VSYNC:
            Render_SetVSync(backend, *(const bool*)input);
            break;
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
void EngineRenderProxy_SignalStopping(Renderer* proxy)
{
	EngineRenderCommandDispatch* dispatch = Proxy_Dispatch(proxy);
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
void EngineRenderProxy_Destroy(Renderer* proxy)
{
    if (!proxy)
        return;

    EngineRenderCommandDispatch* dispatch = Proxy_Dispatch(proxy);
    if (dispatch)
    {
        EngineRenderProxy_SignalStopping(proxy);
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
    proxy->SetSettings = Proxy_SetSettings;
    proxy->GetSettings = Proxy_GetSettings;

    engine->render_worker.backend_renderer = backend;
    engine->renderer = proxy;

    return true;
}