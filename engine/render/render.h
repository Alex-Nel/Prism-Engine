#ifndef RENDER_H
#define RENDER_H

#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include "core/graphics_core.h"
#include "core/resource_core.h"
#include "core/mesh_core.h"
#include "core/overlay_core.h"

#include "render_structures.h"





typedef struct Renderer Renderer;
typedef struct RenderFrame RenderFrame;
typedef struct RenderFrameResult RenderFrameResult;





// ----------------------
// --- Initialization ---
// ----------------------



/// Function pointer for loading graphics API procedures by symbol name.
typedef void* (*Render_LoadProcFn)(const char* name);



/// Severity passed to optional renderer logging callbacks.
typedef enum RenderLogLevel
{
    RENDER_LOG_INFO,
    RENDER_LOG_WARN,
    RENDER_LOG_ERROR
} RenderLogLevel;



/// Optional logging callback; `message` is already formatted and null-terminated.
typedef void (*Render_LogFn)(void* user_data, RenderLogLevel level, const char* message);



/// Host/platform-provided OpenGL surface and context hooks (used when `native_window` is non-NULL).
typedef struct RenderGLSurfaceOps
{
    void* (*create_context)(void* native_window);
    void  (*destroy_context)(void* context);
    bool  (*make_current)(void* native_window, void* context);
    void  (*release_current)(void);
    void  (*swap_buffers)(void* native_window);
    void  (*set_swap_interval)(int interval);
    Render_LoadProcFn get_proc_address;
} RenderGLSurfaceOps;



/// Initialization descriptor passed to `Render_Init`.
typedef struct RenderInitDesc
{
    GraphicsAPI api;
    uint32_t width;
    uint32_t height;

    Render_LogFn log_fn;       ///< Optional logging callback (no-op when NULL).
    void* log_user_data;

    void* native_window;       ///< OpenGL: window handle with `gl_surface`, or NULL with `gl_load_proc` for a host-owned context.
    const RenderGLSurfaceOps* gl_surface;
    Render_LoadProcFn gl_load_proc;
} RenderInitDesc;



/// Initializes a renderer backend from `desc`.
/// @return Owned renderer instance (release with `Render_Shutdown`), or NULL if `desc` is NULL, the API is unimplemented, or init fails.
Renderer* Render_Init(const RenderInitDesc* desc);

/// Formats a message (up to 2047 chars) and forwards it to `fn` (no-op if `fn` or `format` is NULL).
void Render_LogMessage(Render_LogFn fn, void* user_data, RenderLogLevel level, const char* format, ...);










// ------------------------
// --- Renderer V-Table ---
// ------------------------

typedef struct Renderer
{
    GraphicsAPI api;

    // --- Lifecycle ---
    
    void (*Shutdown)(Renderer* r);
    void (*SetVSync)(Renderer* r, bool enabled);
    bool (*MakeCurrent)(Renderer* r);     // May be NULL
    void (*ReleaseCurrent)(Renderer* r);  // May be NULL



    // --- Resource Management ---

    MeshHandle     (*CreateMesh)(Renderer* r, const RenderMeshDesc* desc);
    void           (*UpdateMesh)(Renderer* r, MeshHandle handle, const RenderMeshUpdate* update);
    void           (*DestroyMesh)(Renderer* r, MeshHandle mesh);
    
    TextureHandle  (*CreateTexture)(Renderer* r, const RenderTextureDesc* desc);
    void           (*DestroyTexture)(Renderer* r, TextureHandle texture);

    ShaderHandle   (*CreateShader)(Renderer* r, const RenderShaderDesc* desc);
    void           (*DestroyShader)(Renderer* r, ShaderHandle shader);

    MaterialHandle (*CreateMaterial)(Renderer* r, const RenderMaterialDesc* desc);
    void           (*UpdateMaterial)(Renderer* r, MaterialHandle handle, const RenderMaterialDesc* desc);
    void           (*DestroyMaterial)(Renderer* r, MaterialHandle handle);

    EnvironmentMapHandle (*CreateEnvironmentMap)(Renderer* r, const RenderEnvironmentMapDesc* desc);
    void                 (*DestroyEnvironmentMap)(Renderer* r, EnvironmentMapHandle handle);

    RenderTargetHandle (*CreateRenderTarget)(Renderer* r, uint32_t width, uint32_t height);
    void               (*ResizeRenderTarget)(Renderer* r, RenderTargetHandle target, uint32_t width, uint32_t height);
    void               (*DestroyRenderTarget)(Renderer* r, RenderTargetHandle target);
    uintptr_t          (*GetRenderTargetTexture)(Renderer* r, RenderTargetHandle target);



    // --- Command Submission ---

    void (*DrawWorld)(Renderer* r, const RenderWorld* world);
    void (*DrawFrame)(Renderer* r, const RenderFrame* frame, RenderFrameResult* out_result);



    // --- Settings ---

    void (*SetSettings)(Renderer* r, const RendererSettings* settings);
    RendererSettings (*GetSettings)(Renderer* r);



    // --- Hidden implementation-specific data ---
    void* backend_internal_data;

} Renderer;




















// ----------------------------------------------
// ----- Wrapper functions for the renderer -----
// ----------------------------------------------



/// Shuts down and frees the renderer backend (no-op if NULL).
static inline void Render_Shutdown(Renderer* r)
{
    if (r && r->Shutdown)
        r->Shutdown(r);
}

/// Enables or disables VSync on the renderer's owned surface (no-op for hosted contexts).
static inline void Render_SetVSync(Renderer* r, bool enabled)
{
    if (r && r->SetVSync)
        r->SetVSync(r, enabled);
}

/// Makes the renderer's context current on the calling thread.
/// @return false if `r` is NULL or backend call fails; true if `MakeCurrent` is unimplemented.
static inline bool Render_MakeCurrent(Renderer* r)
{
    if (!r)
        return false;
    if (r->MakeCurrent)
        return r->MakeCurrent(r);
    return true;
}

/// Releases the renderer's current context from the calling thread (no-op if unimplemented).
static inline void Render_ReleaseCurrent(Renderer* r)
{
    if (r && r->ReleaseCurrent)
        r->ReleaseCurrent(r);
}





/// Maps channel count 1/2/3 to R8/RG8/RGB8; all other values map to RGBA8.
static inline RenderPixelFormat Render_PixelFormatFromChannels(uint32_t channels)
{
    if (channels == 1)
        return RENDER_FORMAT_R8;
    if (channels == 2)
        return RENDER_FORMAT_RG8;
    if (channels == 3)
        return RENDER_FORMAT_RGB8;
    return RENDER_FORMAT_RGBA8;
}





/// Creates a GPU mesh from `desc`, returning `{0}` if `r`, `desc`, or callback is NULL or on failure.
static inline MeshHandle Render_CreateMesh(Renderer* r, const RenderMeshDesc* desc)
{
    if (r && r->CreateMesh && desc)
        return r->CreateMesh(r, desc);
    MeshHandle invalid = {0};
    return invalid;
}

/// Convenience wrapper creating a static mesh from `Vertex3D` buffers.
static inline MeshHandle Render_CreateStaticMesh(Renderer* r, const Vertex3D* vertices, uint32_t vertex_count, const uint32_t* indices, uint32_t index_count)
{
    RenderMeshDesc desc = {};
    desc.vertex_format = RENDER_VERTEX_STATIC;
    desc.usage = RENDER_MESH_STATIC;
    desc.vertices = vertices;
    desc.vertex_count = vertex_count;
    desc.indices = indices;
    desc.index_count = index_count;
    return Render_CreateMesh(r, &desc);
}

/// Convenience wrapper creating a static skinned mesh from `Vertex3DSkinned` buffers.
static inline MeshHandle Render_CreateSkinnedMesh(Renderer* r, const Vertex3DSkinned* vertices, uint32_t vertex_count, const uint32_t* indices, uint32_t index_count)
{
    RenderMeshDesc desc = {};
    desc.vertex_format = RENDER_VERTEX_SKINNED;
    desc.usage = RENDER_MESH_STATIC;
    desc.vertices = vertices;
    desc.vertex_count = vertex_count;
    desc.indices = indices;
    desc.index_count = index_count;
    return Render_CreateMesh(r, &desc);
}

/// Convenience wrapper reserving an empty dynamic `Vertex3D` mesh.
static inline MeshHandle Render_CreateDynamicMesh(Renderer* r, uint32_t max_vertices, uint32_t max_indices)
{
    RenderMeshDesc desc = {};
    desc.vertex_format = RENDER_VERTEX_STATIC;
    desc.usage = RENDER_MESH_DYNAMIC;
    desc.max_vertices = max_vertices;
    desc.max_indices = max_indices;
    return Render_CreateMesh(r, &desc);
}

/// Uploads updated vertex/index buffers to an existing mesh (no-op if NULL or invalid handle).
static inline void Render_UpdateMesh(Renderer* r, MeshHandle handle, const RenderMeshUpdate* update)
{
    if (r && r->UpdateMesh && update)
        r->UpdateMesh(r, handle, update);
}

/// Destroys a GPU mesh (no-op if NULL or invalid handle).
static inline void Render_DestroyMesh(Renderer* r, MeshHandle mesh)
{
    if (r && r->DestroyMesh)
        r->DestroyMesh(r, mesh);
}





/// Creates a GPU texture from `desc`, returning `{0}` if `r`, `desc`, or callback is NULL or on failure.
static inline TextureHandle Render_CreateTexture(Renderer* r, const RenderTextureDesc* desc)
{
    if (r && r->CreateTexture && desc)
        return r->CreateTexture(r, desc);
    TextureHandle invalid = {0};
    return invalid;
}

/// Convenience wrapper creating an 8-bit 2D texture from raw pixels.
static inline TextureHandle Render_CreateTexture2D(Renderer* r, const void* pixels, uint32_t width, uint32_t height, uint32_t channels)
{
    RenderTextureDesc desc = {};
    desc.type = RENDER_TEXTURE_2D;
    desc.format = Render_PixelFormatFromChannels(channels);
    desc.width = width;
    desc.height = height;
    desc.pixels = pixels;
    return Render_CreateTexture(r, &desc);
}

/// Convenience wrapper creating an 8-bit cubemap texture from 6 face buffers.
static inline TextureHandle Render_CreateCubemap(Renderer* r, const uint8_t* right, const uint8_t* left, const uint8_t* top, const uint8_t* bottom, const uint8_t* front, const uint8_t* back, uint32_t width, uint32_t height, uint32_t channels)
{
    RenderTextureDesc desc = {};
    desc.type = RENDER_TEXTURE_CUBE;
    desc.format = Render_PixelFormatFromChannels(channels);
    desc.width = width;
    desc.height = height;
    desc.cube_faces[0] = right;
    desc.cube_faces[1] = left;
    desc.cube_faces[2] = top;
    desc.cube_faces[3] = bottom;
    desc.cube_faces[4] = front;
    desc.cube_faces[5] = back;
    return Render_CreateTexture(r, &desc);
}

/// Destroys a GPU texture (no-op if NULL or invalid handle).
static inline void Render_DestroyTexture(Renderer* r, TextureHandle texture)
{
    if (r && r->DestroyTexture)
        r->DestroyTexture(r, texture);
}





/// Compiles and uploads a shader from `desc`, returning `{0}` if `r`, `desc`, or callback is NULL or on failure.
static inline ShaderHandle Render_CreateShader(Renderer* r, const RenderShaderDesc* desc)
{
    if (r && r->CreateShader && desc)
        return r->CreateShader(r, desc);
    ShaderHandle invalid = {0};
    return invalid;
}

/// Convenience wrapper creating a shader from null-terminated GLSL vertex and fragment source strings.
static inline ShaderHandle Render_CreateShaderGLSL(Renderer* r, const char* vertex_source, const char* fragment_source)
{
    RenderShaderDesc desc = {};
    desc.format = RENDER_SHADER_GLSL_SOURCE;
    desc.vertex_code = vertex_source;
    desc.fragment_code = fragment_source;
    return Render_CreateShader(r, &desc);
}

/// Destroys a GPU shader (no-op if NULL or invalid handle).
static inline void Render_DestroyShader(Renderer* r, ShaderHandle shader)
{
    if (r && r->DestroyShader)
        r->DestroyShader(r, shader);
}





/// Creates a GPU material from `desc`, returning `{0}` if `r`, `desc`, or callback is NULL or on failure.
static inline MaterialHandle Render_CreateMaterial(Renderer* r, const RenderMaterialDesc* desc)
{
    if (r && r->CreateMaterial && desc)
        return r->CreateMaterial(r, desc);
    MaterialHandle invalid = {0};
    return invalid;
}

/// Updates an existing GPU material from `desc` (no-op if NULL or invalid handle).
static inline void Render_UpdateMaterial(Renderer* r, MaterialHandle handle, const RenderMaterialDesc* desc)
{
    if (r && r->UpdateMaterial && desc)
        r->UpdateMaterial(r, handle, desc);
}

/// Destroys a GPU material (no-op if NULL or invalid handle).
static inline void Render_DestroyMaterial(Renderer* r, MaterialHandle handle)
{
    if (r && r->DestroyMaterial)
        r->DestroyMaterial(r, handle);
}





/// Creates GPU IBL resources from HDR pixels, or wraps an existing cubemap as a skybox-only environment.
static inline EnvironmentMapHandle Render_CreateEnvironmentMap(Renderer* r, const RenderEnvironmentMapDesc* desc)
{
    if (r && r->CreateEnvironmentMap && desc)
        return r->CreateEnvironmentMap(r, desc);
    EnvironmentMapHandle invalid = {0};
    return invalid;
}

/// Destroys an environment map and any textures it owns (no-op if NULL or invalid handle).
static inline void Render_DestroyEnvironmentMap(Renderer* r, EnvironmentMapHandle handle)
{
    if (r && r->DestroyEnvironmentMap)
        r->DestroyEnvironmentMap(r, handle);
}





/// Creates an offscreen color + depth render target, returning `{0}` if unsupported or pool is full.
static inline RenderTargetHandle Render_CreateRenderTarget(Renderer* r, uint32_t width, uint32_t height)
{
    if (r && r->CreateRenderTarget)
        return r->CreateRenderTarget(r, width, height);
    RenderTargetHandle invalid = {0};
    return invalid;
}

/// Resizes a render target's attachments while keeping its native color texture handle stable.
static inline void Render_ResizeRenderTarget(Renderer* r, RenderTargetHandle target, uint32_t width, uint32_t height)
{
    if (r && r->ResizeRenderTarget)
        r->ResizeRenderTarget(r, target, width, height);
}

/// Destroys an offscreen render target (no-op if NULL or invalid handle).
static inline void Render_DestroyRenderTarget(Renderer* r, RenderTargetHandle target)
{
    if (r && r->DestroyRenderTarget)
        r->DestroyRenderTarget(r, target);
}

/// Returns the backend-native color texture handle (`GLuint` on OpenGL), or 0 if invalid or unsupported.
static inline uintptr_t Render_GetRenderTargetTexture(Renderer* r, RenderTargetHandle target)
{
    if (r && r->GetRenderTargetTexture)
        return r->GetRenderTargetTexture(r, target);
    return 0;
}










/// Draws a single view snapshot (caller pointers must remain valid for the duration of the call).
static inline void Render_DrawWorld(Renderer* r, const RenderWorld* world)
{
    if (r && r->DrawWorld && world)
        r->DrawWorld(r, world);
}

/// Draws a complete frame (resize, all views, UI overlays, optional stats/probe results, and present).
static inline void Render_DrawFrame(Renderer* r, const RenderFrame* frame, RenderFrameResult* out_result)
{
    if (r && r->DrawFrame && frame)
        r->DrawFrame(r, frame, out_result);
}










/// Applies `settings` to the renderer backend (no-op if NULL).
static inline void Render_SetSettings(Renderer* r, const RendererSettings* settings)
{
    if (r && r->SetSettings && settings)
        r->SetSettings(r, settings);
}

/// Returns the current renderer settings (zeroed struct if `r` is NULL or unimplemented).
static inline RendererSettings Render_GetSettings(Renderer* r)
{
    if (r && r->GetSettings)
        return r->GetSettings(r);
    RendererSettings empty = {0};
    return empty;
}

/// Sets display gamma, clamped to a minimum of `0.1f`.
static inline void Render_SetGamma(Renderer* r, float gamma)
{
    if (!r)
        return;
    RendererSettings s = Render_GetSettings(r);
    s.gamma = gamma;
    if (gamma < 0.1f)
        s.gamma = 0.1f;
    Render_SetSettings(r, &s);
}

/// Sets directional shadow map resolution, clamped to `[256, 8192]`.
static inline void Render_SetShadowMapResolution(Renderer* r, uint32_t resolution)
{
    if (!r)
        return;
    if (resolution < 256)
        resolution = 256;
    if (resolution > 8192)
        resolution = 8192;
    RendererSettings s = Render_GetSettings(r);
    s.shadow_map_resolution = resolution;
    Render_SetSettings(r, &s);
}

/// Enables or disables Screen Space Ambient Occlusion.
static inline void Render_SetSSAOEnabled(Renderer* r, bool enabled)
{
    if (!r)
        return;
    RendererSettings s = Render_GetSettings(r);
    s.enable_ssao = enabled;
    Render_SetSettings(r, &s);
}





#endif