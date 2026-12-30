#include "render/render.h"
#include "render/render_frame.h"

#include <stdlib.h>
#include <string.h>



// Only valid-looking IDs are neededso other modules don't panic.
// Just increment a counter every time a resource is "created".
typedef struct Headless_Backend
{
    uint32_t resource_counter;
    RendererSettings settings;
} Headless_Backend;


// --- No-Op Functions ---

static void Headless_Shutdown(Renderer* r)
{
    if (!r)
        return;

    free(r->backend_internal_data);
    free(r); 
}

static void Headless_SetSettings(Renderer* r, const RendererSettings* settings)
{
    if (!r || !r->backend_internal_data || !settings)
        return;

    Headless_Backend* internal = (Headless_Backend*)r->backend_internal_data;
    internal->settings.enable_ssao = settings->enable_ssao;
    internal->settings.enable_shadows = settings->enable_shadows;
    internal->settings.enable_lighting = settings->enable_lighting;
    internal->settings.enable_skybox = settings->enable_skybox;
    internal->settings.enable_transparency = settings->enable_transparency;
    internal->settings.wireframe_mode = settings->wireframe_mode;
    if (settings->shadow_map_resolution > 0)
        internal->settings.shadow_map_resolution = settings->shadow_map_resolution;
    if (settings->resolution_scale > 0.0f)
    {
        float scale = settings->resolution_scale;
        if (scale < 0.25f) scale = 0.25f;
        if (scale > 1.0f) scale = 1.0f;
        internal->settings.resolution_scale = scale;
    }
    if (settings->gamma > 0.01f)
        internal->settings.gamma = settings->gamma;
    if (settings->exposure > 0.001f)
        internal->settings.exposure = settings->exposure;
    if (settings->max_draw_items > 0)
        internal->settings.max_draw_items = settings->max_draw_items;
    internal->settings.max_active_local_lights = settings->max_active_local_lights;
}

static RendererSettings Headless_GetSettings(Renderer* r)
{
    if (!r || !r->backend_internal_data)
    {
        RendererSettings empty = {0};
        return empty;
    }
    return ((Headless_Backend*)r->backend_internal_data)->settings;
}

static void Headless_DrawWorld(Renderer* r, const RenderWorld* world) {}
static void Headless_DrawFrame(Renderer* r, const RenderFrame* frame, RenderFrameResult* out_result)
{
    (void)r;
    if (!out_result)
        return;

    memset(out_result, 0, sizeof(*out_result));
    if (frame)
        out_result->frame_id = frame->frame_id;
}
static void Headless_SetVSync(Renderer* r, bool enabled) {}


// --- Fake Resource Creators ---

static MeshHandle Headless_CreateMesh(Renderer* r, const RenderMeshDesc* desc)
{
    if (!r || !r->backend_internal_data)
        return (MeshHandle){0};

    Headless_Backend* internal = (Headless_Backend*)r->backend_internal_data;
    return (MeshHandle){ ++internal->resource_counter };
}

static void Headless_UpdateMesh(Renderer* r, MeshHandle handle, const RenderMeshUpdate* update) {}

static void Headless_DestroyMesh(Renderer* r, MeshHandle mesh) {}



static TextureHandle Headless_CreateTexture(Renderer* r, const RenderTextureDesc* desc)
{
    if (!r || !r->backend_internal_data)
        return (TextureHandle){0};

    Headless_Backend* internal = (Headless_Backend*)r->backend_internal_data;
    return (TextureHandle){ ++internal->resource_counter };
}

static void Headless_DestroyTexture(Renderer* r, TextureHandle texture) {}



static ShaderHandle Headless_CreateShader(Renderer* r, const RenderShaderDesc* desc)
{
    if (!r || !r->backend_internal_data)
        return (ShaderHandle){0};

    Headless_Backend* internal = (Headless_Backend*)r->backend_internal_data;
    return (ShaderHandle){ ++internal->resource_counter };
}

static void Headless_DestroyShader(Renderer* r, ShaderHandle shader) {}



static MaterialHandle Headless_CreateMaterial(Renderer* r, const RenderMaterialDesc* desc)
{
    if (!r || !r->backend_internal_data)
        return (MaterialHandle){0};

    Headless_Backend* internal = (Headless_Backend*)r->backend_internal_data;
    return (MaterialHandle){ ++internal->resource_counter };
}

static void Headless_UpdateMaterial(Renderer* r, MaterialHandle handle, const RenderMaterialDesc* desc) {}
static void Headless_DestroyMaterial(Renderer* r, MaterialHandle handle) {}




static EnvironmentMapHandle Headless_CreateEnvironmentMap(Renderer* r, const RenderEnvironmentMapDesc* desc)
{
    if (!r || !r->backend_internal_data)
        return (EnvironmentMapHandle){0};
    
    Headless_Backend* internal = (Headless_Backend*)r->backend_internal_data;
    return (EnvironmentMapHandle){ ++internal->resource_counter };
}

static void Headless_DestroyEnvironmentMap(Renderer* r, EnvironmentMapHandle handle) {}



// --- Headless initialization Function ---
Renderer* Headless_Init()
{
    Renderer* r = malloc(sizeof(Renderer));
    Headless_Backend* internal = malloc(sizeof(Headless_Backend));
    if (!r || !internal)
    {
        free(r);
        free(internal);
        return NULL;
    }
    memset(r, 0, sizeof(Renderer));
    memset(internal, 0, sizeof(Headless_Backend));
    
    internal->resource_counter = 1; // Start at 1, since 0 is usually "Invalid"
    internal->settings.enable_ssao = true;
    internal->settings.enable_shadows = true;
    internal->settings.enable_lighting = true;
    internal->settings.enable_skybox = true;
    internal->settings.enable_transparency = true;
    internal->settings.wireframe_mode = false;
    internal->settings.resolution_scale = 1.0f;
    internal->settings.gamma = 2.2f;
    internal->settings.exposure = 1.0f;
    internal->settings.max_draw_items = 32768;
    internal->settings.max_shadow_cascades = 4;
    internal->settings.max_reflection_probes = 16;
    
    r->backend_internal_data = internal;
    r->api = GRAPHICS_API_NONE;

    // Map all the dummy functions
    r->Shutdown = Headless_Shutdown;
    r->SetVSync = Headless_SetVSync;
    
    r->CreateMesh = Headless_CreateMesh;
    r->UpdateMesh = Headless_UpdateMesh;
    r->DestroyMesh = Headless_DestroyMesh;
    r->CreateTexture = Headless_CreateTexture;
    r->DestroyTexture = Headless_DestroyTexture;
    r->CreateShader = Headless_CreateShader;
    r->DestroyShader = Headless_DestroyShader;
    r->CreateMaterial = Headless_CreateMaterial;
    r->UpdateMaterial = Headless_UpdateMaterial;
    r->DestroyMaterial = Headless_DestroyMaterial;

    r->CreateEnvironmentMap = Headless_CreateEnvironmentMap;
    r->DestroyEnvironmentMap = Headless_DestroyEnvironmentMap;

    r->DrawWorld = Headless_DrawWorld;
    r->DrawFrame = Headless_DrawFrame;

    r->SetSettings = Headless_SetSettings;
    r->GetSettings = Headless_GetSettings;

    return r;
}