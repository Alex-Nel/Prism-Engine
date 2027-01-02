#include "external/glad/glad.h"

#include "render/render.h"
#include "render/render_frame.h"
#include "opengl_surface.h"
#include "opengl_uniforms.h"
#include "render/shadow_cascades.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>



#define MAX_DIR_LIGHTS 4
#define MAX_POINT_LIGHTS 512
#define MAX_SPOT_LIGHTS 512

#define MAX_RESOURCES 8192
#define MAX_COMMANDS 32768
#define MAX_REFLECTION_PROBES 16
#define MAX_SHADOW_CASCADES RENDER_MAX_SHADOW_CASCADES

#define MAX_RENDER_TARGETS 8

#define MAX_SHADOW_CASTING_SPOTLIGHTS 8
#define MAX_SHADOW_CASTING_POINT_LIGHTS 8
#define OPENGL_GPU_QUERY_RING_SIZE 4

#define SHADOW_WIDTH SHADOW_MAP_RESOLUTION_DEFAULT
#define SHADOW_HEIGHT SHADOW_MAP_RESOLUTION_DEFAULT



// Struct for a global render state
typedef struct RenderState
{
    uint32_t window_width;
    uint32_t window_height;
    uint32_t render_width;
    uint32_t render_height;
    uint32_t viewport_x;      // Active view OpenGL bottom-left X in output pixels
    uint32_t viewport_y;      // Active view OpenGL bottom-left Y in output pixels
    uint32_t viewport_width;  // Active view width in output pixels
    uint32_t viewport_height; // Active view height in output pixels
    GLuint output_fbo;     // Framebuffer the current view resolves into. 0 is the default framebuffer
    Matrix4 view_matrix;
    Matrix4 projection_matrix;
    Vector3 camera_pos;

    DirectionalLightData dir_lights[MAX_DIR_LIGHTS];
    uint32_t dir_light_count;

    PointLightData point_lights[MAX_POINT_LIGHTS];
    uint32_t point_light_count;

    SpotLightData spot_lights[MAX_SPOT_LIGHTS];
    uint32_t spot_light_count;

    ReflectionProbeData reflection_probes[MAX_REFLECTION_PROBES];
    uint32_t reflection_probe_count;

    Matrix4 light_space_matrices[MAX_SHADOW_CASCADES];
    Matrix4 spot_light_matrices[MAX_SHADOW_CASTING_SPOTLIGHTS];

    float shadow_texel_world_sizes[MAX_SHADOW_CASCADES];
    float cascade_splits[MAX_SHADOW_CASCADES - 1];
    Vector3 camera_forward;
    Vector3 camera_right;
    Vector3 camera_up;
    Vector3 shadow_camera_pos;
    float shadow_camera_near;
    float shadow_camera_far;
    float shadow_camera_fov;
    float shadow_camera_aspect;
    uint32_t shadow_cascade_count;
    float cascade_blend_fraction;

    RenderClearFlags clear_flags;
    Color clear_color;

    Color global_ambient_color;
    float global_ambient_illumination;
    RendererSettings settings;

    bool has_env_map;
    EnvironmentMapHandle env_map;
    bool has_probe_source_env_map;
    EnvironmentMapHandle probe_source_env_map;
} RenderState;





// Struct for an offscreen output target (color texture + depth renderbuffer)
typedef struct GLRenderTarget
{
    GLuint fbo;
    GLuint color;
    GLuint depth;
    uint32_t width;
    uint32_t height;
    bool active;
} GLRenderTarget;





// Struct for holding mesh data for OpenGL
typedef struct GLMesh
{
    GLuint vao;
    GLuint vbo;
    GLuint ebo;
    float bounding_radius;
    uint32_t index_count;
    uint32_t max_vertices;
    uint32_t max_indices;
    bool is_dynamic;
    bool is_skinned;
    bool active;
} GLMesh;



// Struct for holding shaders for OpenGL

typedef struct GLShader
{
    GLuint program;
    bool active;
} GLShader;



// Struct for holding textures for OpenGL
typedef struct GLTexture
{
    GLuint id;
    bool active;
} GLTexture;



// Struct for holding materials for OpenGL
typedef struct GLMaterial
{
    bool active;
    ShaderHandle shader;
    TextureHandle albedo;
    TextureHandle normal;
    TextureHandle metallic;
    TextureHandle roughness;
    TextureHandle ao;
    MaterialProperties properties;
} GLMaterial;



// Struct for holding environment maps for OpenGL
typedef struct GLEnvironmentMap
{
    bool active;
    bool has_ibl;
    bool owns_skybox;
    bool owns_irradiance;
    bool owns_prefilter;
    bool owns_brdf_lut;
    TextureHandle skybox;
    TextureHandle irradiance;
    TextureHandle prefilter;
    TextureHandle brdf_lut;
} GLEnvironmentMap;



// Struct for holding reflection probes for OpenGL
typedef struct GLReflectionProbe
{
    bool active;
    bool seen_this_frame;
    uint32_t entity_id;
    uint32_t captured_revision;
    Vector3 captured_position;
    uint32_t capture_resolution;
    uint32_t captured_global_skybox_id;
    EnvironmentMapHandle environment;
} GLReflectionProbe;





// Struct for GPU timers
typedef struct GLGpuTimerSlot
{
    GLuint queries[RENDER_FRAME_MAX_VIEWS][RENDER_TIMED_PASS_COUNT];
    bool issued[RENDER_FRAME_MAX_VIEWS][RENDER_TIMED_PASS_COUNT];
    bool pending;
    uint64_t frame_id;
} GLGpuTimerSlot;



// Stats for OpenGL specifically
typedef struct GLRendererStats
{
    RenderStats current;
    RenderStats published;
    RenderStats latest_gpu;
    GLGpuTimerSlot timer_slots[OPENGL_GPU_QUERY_RING_SIZE];
    int32_t active_timer_slot;
    uint32_t current_view;
    RenderTimedPass active_pass;
    bool frame_active;
    bool pass_active;
} GLRendererStats;





// --- Sub-Systems for the render pipeline---

typedef struct GL_ForwardPipeline
{
    ShaderHandle default_shader;
    ShaderHandle animated_shader;
} GL_ForwardPipeline;


typedef struct GL_DeferredPipeline
{
    ShaderHandle deferred_shader;
    ShaderHandle volume_shader;
    ShaderHandle spot_volume_shader;
    ShaderHandle probe_volume_shader;
    ShaderHandle post_shader;
    uint32_t lighting_fbo;
    uint32_t lighting_texture;
    uint32_t sphere_vao;
    uint32_t sphere_vbo;
    uint32_t sphere_ebo;
    uint32_t sphere_index_count;
} GL_DeferredPipeline;


typedef struct GL_ShadowPipeline
{
    // Directional Light Cascades
    GLuint depthMapFBO;
    GLuint depthMapTextureArray;

    // Spotlight shadows
    GLuint spotDepthMapFBO;
    GLuint spotDepthMapTextureArray;

    // Point Light shadows
    GLuint pointDepthMapFBO;
    GLuint pointDepthMaps[MAX_SHADOW_CASTING_POINT_LIGHTS];

    // Shaders
    ShaderHandle static_shader;
    ShaderHandle skinned_shader;
    ShaderHandle point_static_shader;
    ShaderHandle point_skinned_shader;
} GL_ShadowPipeline;


typedef struct GL_SSAOPipeline
{
    GLuint gBufferFBO;
    GLuint gPosition;
    GLuint gNormal;
    GLuint gDepth;
    GLenum gDepthFormat;
    GLenum gDepthAttachment;
    GLuint gAlbedoSpec;

    GLuint ssaoFBO;
    GLuint ssaoBlurFBO;
    GLuint ssaoColorBuffer;
    GLuint ssaoColorBufferBlur;

    Vector3 kernel[64];
    GLuint noiseTexture;
    GLuint fallbackWhiteTexture;

    ShaderHandle g_buffer_shader;
    ShaderHandle g_buffer_skinned_shader;
    ShaderHandle ssao_shader;
    ShaderHandle blur_shader;
} GL_SSAOPipeline;


typedef struct GL_SkyboxPipeline
{
    uint32_t vao;
    uint32_t vbo;
    ShaderHandle default_shader;
} GL_SkyboxPipeline;


typedef struct GL_OverlayPipeline
{
    GLuint vbo, vao, ebo;
    ShaderHandle shader;
} GL_OverlayPipeline;


typedef struct GL_IBLPipeline
{
    ShaderHandle equirectangular_to_cubemap;
    ShaderHandle irradiance_convolution;
    ShaderHandle prefilter;
    ShaderHandle brdf;
    ShaderHandle probe_skybox;
    
    uint32_t capture_fbo;
    uint32_t capture_rbo;
    
    uint32_t cube_vao;
    uint32_t cube_vbo;
    
    uint32_t quad_vao;
    uint32_t quad_vbo;
} GL_IBLPipeline;





// The main backend of the OpenGL renderer
typedef struct OpenGL_Backend
{
    GLMesh mesh_pool[MAX_RESOURCES];
    GLShader shader_pool[MAX_RESOURCES];
    GLTexture texture_pool[MAX_RESOURCES];
    GLMaterial material_pool[MAX_RESOURCES];
    GLEnvironmentMap env_map_pool[MAX_RESOURCES];
    GLRenderTarget render_target_pool[MAX_RENDER_TARGETS];

    RenderItem command_queue[MAX_COMMANDS];
    uint32_t command_count;
    GLReflectionProbe reflection_probes[MAX_REFLECTION_PROBES];
    RenderProbeResult probe_results[MAX_REFLECTION_PROBES];
    uint32_t probe_result_count;

    uint32_t quad_vao;
    uint32_t quad_vbo;

    Render_LogFn log_fn;
    void* log_user_data;
    
    RenderState state;

    GL_ForwardPipeline  forward;
    GL_DeferredPipeline deferred;
    GL_ShadowPipeline   shadow;
    GL_SSAOPipeline     ssao;
    GL_SkyboxPipeline   skybox;
    GL_OverlayPipeline  overlay;
    GL_IBLPipeline      ibl;

    GLuint default_white_texture;
    GLuint default_normal_texture;
    GLuint default_black_texture;

    GLuint ubos[OPENGL_UBO_COUNT];

    GLRendererStats stats;
    RenderGLSurface surface;
} OpenGL_Backend;










/// Returns the active per-view draw item limit, clamped to `(0, MAX_COMMANDS]`.
static inline uint32_t OpenGL_MaxDrawItems(const OpenGL_Backend* internal)
{
    uint32_t cap = internal->state.settings.max_draw_items;
    if (cap == 0 || cap > MAX_COMMANDS)
        return MAX_COMMANDS;
    return cap;
}



/// Returns the active environment map slot for `handle`, or NULL if invalid or inactive.
static inline GLEnvironmentMap* OpenGL_GetEnvMap(OpenGL_Backend* internal, EnvironmentMapHandle handle)
{
    if (!internal || handle.id == 0 || handle.id >= MAX_RESOURCES)
        return NULL;
    GLEnvironmentMap* env = &internal->env_map_pool[handle.id];
    return env->active ? env : NULL;
}



/// Returns the GL texture object ID for an active handle, or 0 if invalid or inactive.
static inline GLuint OpenGL_TextureGL(OpenGL_Backend* internal, TextureHandle handle)
{
    if (!internal || handle.id == 0 || handle.id >= MAX_RESOURCES)
        return 0;
    if (!internal->texture_pool[handle.id].active)
        return 0;
    return internal->texture_pool[handle.id].id;
}



/// Remaps a `[0, 1]` Z projection (or `proj * view`) matrix to OpenGL `[-1, 1]` clip space (`z' = 2*z - w`).
static inline Matrix4 OpenGL_ProjectionToGL(Matrix4 m)
{
    Matrix4 remap = Matrix4Identity();
    remap.m22 = 2.0f;
    remap.m23 = -1.0f;
    return Matrix4Multiply(remap, m);
}





// Macro for the Log function
#define OpenGL_LogError(internal, ...) \
    Render_LogMessage((internal) ? (internal)->log_fn : NULL, (internal) ? (internal)->log_user_data : NULL, RENDER_LOG_ERROR, __VA_ARGS__)





// --- OpenGL Lifecycle Functions ---

/// Initializes the OpenGL renderer backend, loading GL functions and creating default pipelines/targets.
/// @return Owned renderer instance, or NULL if `desc` lacks a window+surface pair or a host GL loader, or if init fails.
Renderer* OpenGL_Init(const RenderInitDesc* desc);

/// Destroys pooled resources, internal pipeline GL objects, overlay, stats, UBOs, and surface, then frees `r` (no-op if NULL).
void OpenGL_Shutdown(Renderer* r);

/// Generates the unit UV sphere mesh used for deferred local-light volumes.
void OpenGL_GenerateLightSphere(OpenGL_Backend* internal);

/// Compiles all embedded forward, deferred, shadow, skybox, overlay, SSAO, and IBL shaders.
void OpenGL_InitPipelines(OpenGL_Backend* internal);

/// Applies renderer settings, reallocating directional cascades or deferred targets when sizes change.
/// @note `resolution_scale > 0` clamps to `[0.25, 1.0]`; `gamma <= 0.01` and `exposure <= 0.001` keep current.
void OpenGL_SetSettings(Renderer* r, const RendererSettings* settings);

/// Returns the current OpenGL renderer settings (zeroed struct if `r` is NULL).
RendererSettings OpenGL_GetSettings(Renderer* r);

/// Updates window dimensions, reallocates scaled deferred targets if needed, and sets `glViewport`.
void OpenGL_Resize(Renderer* r, uint32_t width, uint32_t height);

/// Swaps buffers on an owned surface, or binds framebuffer 0 on a hosted renderer.
void OpenGL_Present(Renderer* r);

/// Sets swap interval on an owned surface (no-op for hosted contexts).
void OpenGL_SetVSync(Renderer* r, bool enabled);

/// Makes the renderer's owned OpenGL surface current on the calling thread.
bool OpenGL_MakeCurrent(Renderer* r);

/// Releases the renderer's current OpenGL context from the calling thread.
void OpenGL_ReleaseCurrent(Renderer* r);





// --- OpenGL Resource Management Functions ---

/// Allocates and uploads a static, skinned, or dynamic GPU mesh from `desc`, returning `{0}` on failure or full pool.
MeshHandle OpenGL_CreateMesh(Renderer* r, const RenderMeshDesc* desc);

/// Uploads new vertex and index buffers to an active mesh and recomputes `bounding_radius`.
void OpenGL_UpdateMesh(Renderer* r, MeshHandle handle, const RenderMeshUpdate* update);

/// Deletes a mesh's VAO/VBO/EBO and releases its pool slot (no-op on invalid/inactive handle).
void OpenGL_DestroyMesh(Renderer* r, MeshHandle mesh);


/// Allocates and uploads a 2D (8-bit or float HDR) or 8-bit cubemap texture, returning `{0}` on failure or full pool.
TextureHandle OpenGL_CreateTexture(Renderer* r, const RenderTextureDesc* desc);

/// Deletes a texture's GL object and releases its pool slot (no-op on invalid/inactive handle).
void OpenGL_DestroyTexture(Renderer* r, TextureHandle texture);


/// Creates a GPU environment map: bakes full IBL from RGB float HDR pixels, or wraps an existing cubemap as skybox-only.
/// @note Restores `capture_rbo` to 512x512 and calls `OpenGL_Resize` after HDR baking.
EnvironmentMapHandle OpenGL_CreateEnvironmentMap(Renderer* r, const RenderEnvironmentMapDesc* desc);

/// Destroys an environment map and any textures it owns (safe with NULL `r`).
void OpenGL_DestroyEnvironmentMap(Renderer* r, EnvironmentMapHandle handle);

/// Internal helper deleting an environment map's owned textures and clearing its pool slot.
void OpenGL_DestroyEnvMapInternal(OpenGL_Backend* internal, EnvironmentMapHandle handle);


/// Compiles and links a GLSL vertex/fragment shader program and binds standardized UBO and sampler slots.
/// @return Pool handle, or `{0}` on unsupported format, compile/link failure, or full pool.
ShaderHandle OpenGL_CreateShader(Renderer* r, const RenderShaderDesc* desc);

/// Compiles and links an internal engine shader (optional geometry stage), returning `{0}` on failure.
ShaderHandle OpenGL_CompileInternalShader(OpenGL_Backend* internal, const char* name, const char* vertex_src, const char* geom_src, const char* fragment_src);

/// Deletes a shader program and releases its pool slot (no-op on invalid/inactive handle).
void OpenGL_DestroyShader(Renderer* r, ShaderHandle shader);

/// Binds standardized `std140` UBO block slots and sampler texture units on a linked GL program.
void OpenGL_BindShaderSlots(GLuint program);

/// Uploads `size` bytes into `slot`, orphaning previous buffer storage (`GL_DYNAMIC_DRAW`).
void OpenGL_UploadUBO(OpenGL_Backend* internal, OpenGL_UBOSlot slot, const void* data, size_t size);


/// Allocates a material slot from `desc`, returning `{0}` if `desc` is NULL or pool is full.
MaterialHandle OpenGL_CreateMaterial(Renderer* r, const RenderMaterialDesc* desc);

/// Overwrites an active material slot's descriptor (no-op on NULL `desc` or invalid/inactive handle).
void OpenGL_UpdateMaterial(Renderer* r, MaterialHandle handle, const RenderMaterialDesc* desc);

/// Marks a material slot inactive (no-op on invalid handle).
void OpenGL_DestroyMaterial(Renderer* r, MaterialHandle handle);


/// Allocates and returns a copy of `src` rotated 90 degrees clockwise (caller must `free()`, NULL on invalid args or OOM).
uint8_t* OpenGL_RotatePixels90CW(const uint8_t* src, int w, int h, int c);

/// Allocates and returns a copy of `src` rotated 90 degrees counter-clockwise (caller must `free()`, NULL on invalid args or OOM).
uint8_t* OpenGL_RotatePixels90CCW(const uint8_t* src, int w, int h, int c);


/// Creates an offscreen RGBA8 color + matching-format depth render target, returning `{0}` if pool is full.
RenderTargetHandle OpenGL_CreateRenderTarget(Renderer* r, uint32_t width, uint32_t height);

/// Reallocates a render target's attachments keeping its GL texture name stable (no-op if unchanged or invalid).
void OpenGL_ResizeRenderTarget(Renderer* r, RenderTargetHandle target, uint32_t width, uint32_t height);

/// Deletes a render target's FBO, color texture, and depth renderbuffer (resets `state.output_fbo` to 0 if bound).
void OpenGL_DestroyRenderTarget(Renderer* r, RenderTargetHandle target);

/// Returns a render target's GL color texture name as `uintptr_t`, or 0 if invalid.
uintptr_t OpenGL_GetRenderTargetTexture(Renderer* r, RenderTargetHandle target);

/// Returns a render target's FBO name, or 0 (the default framebuffer) if invalid.
GLuint OpenGL_GetRenderTargetFBO(OpenGL_Backend* internal, RenderTargetHandle target);





// --- OpenGL Shadow Pipeline Functions ---

/// Renders frustum-culled shadow casters in `command_queue` using `light_space_matrix`.
/// @pre Caller must bind the target shadow FBO, viewport, polygon offset, and cull state.
void OpenGL_DrawShadowQueue(OpenGL_Backend* internal, const Matrix4* light_space_matrix);

/// Renders directional cascade, spot (up to 8), and point (up to 8) shadow maps for the current view.
void OpenGL_ExecuteShadowPass(OpenGL_Backend* internal);





// --- OpenGL Render Pipeline Functions ---

/// Binds `internal->state.output_fbo` and sets its matching draw/read color buffer (`GL_BACK` for 0).
void OpenGL_BindOutputFramebuffer(OpenGL_Backend* internal);

/// Renders opaque items `[0, opaque_count)` into the scaled G-buffer (respecting frustum culling and wireframe mode).
void ExecuteGBufferPass(OpenGL_Backend* internal, uint32_t opaque_count);

/// Accumulates global, probe, point, and spot lighting in linear HDR and tone-maps to `output_fbo`.
/// When `enable_lighting` is false, blits raw `gAlbedoSpec` directly through the post shader.
void ExecuteDeferredLightingPass(OpenGL_Backend* internal);

/// Computes and blurs the half-resolution SSAO buffer from G-buffer position and normal textures.
void ExecuteSSAOPass(OpenGL_Backend* internal);

/// Renders queued items `[start_idx, end_idx)` with the forward pipeline (materials, shadows, skinning).
void OpenGL_RenderCommandBatch(OpenGL_Backend* internal, uint32_t start_idx, uint32_t end_idx);

/// Draws the current view's environment skybox cubemap at maximum depth (`GL_LEQUAL`).
void OpenGL_DrawSkybox(OpenGL_Backend* internal);

/// Renders one complete view snapshot (shadows, dirty probes, deferred opaque, skybox, transparents).
void OpenGL_DrawWorld(Renderer* r, const RenderWorld* world);

/// Renders a complete frame (resize, all views, retained/immediate UI overlays onto FBO 0, stats/probe results, present).
/// @param out_result Optional output receiving frame stats and probe capture status.
void OpenGL_DrawFrame(Renderer* r, const RenderFrame* frame, RenderFrameResult* out_result);

/// Copies up to `max_count` probe capture results into `out`, or returns total count if `out` is NULL.
uint32_t OpenGL_GetProbeResults(Renderer* r, RenderProbeResult* out, uint32_t max_count);


/// Copies the most recently published frame stats into `out` (zeroed if `r` is NULL).
void OpenGL_GetStats(Renderer* r, RenderStats* out);

/// Allocates the ring of OpenGL timer query objects for GPU pass profiling.
void OpenGL_StatsInit(OpenGL_Backend* internal);

/// Deletes all OpenGL timer query objects and zeroes stats state.
void OpenGL_StatsShutdown(OpenGL_Backend* internal);





// --- OpenGL Overlay Pipeline Functions ---

/// Creates the VAO, VBO, and EBO used by the 2D overlay renderer.
void OpenGL_OverlayInit(Renderer* r);

/// Deletes the overlay VAO, VBO, EBO, and shader (safe with NULL `r`).
void OpenGL_OverlayShutdown(Renderer* r);

/// Renders a 2D overlay draw list using top-down coordinates (`clip_w/h <= 0` disables scissoring).
void OpenGL_DrawOverlay(Renderer* r, const OverlayDrawList* list, uint32_t width, uint32_t height);