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



// Structs for holding shaders for OpenGL

typedef struct GLUniformCacheEntry
{
    char* name;
    uint32_t hash;
    GLint location;
} GLUniformCacheEntry;

typedef struct GLUniformCache
{
    GLUniformCacheEntry* entries;
    uint32_t count;
    uint32_t capacity;
} GLUniformCache;

typedef struct GLShader
{
    GLuint program;
    bool active;
    GLUniformCache uniforms;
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

    uint32_t shader_high_watermark;
    GLShader* last_uniform_shader;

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










// Inline functions to get the max draw items for a opengl context
static inline uint32_t OpenGL_MaxDrawItems(const OpenGL_Backend* internal)
{
    uint32_t cap = internal->state.settings.max_draw_items;
    if (cap == 0 || cap > MAX_COMMANDS)
        return MAX_COMMANDS;
    return cap;
}



static inline GLEnvironmentMap* OpenGL_GetEnvMap(OpenGL_Backend* internal, EnvironmentMapHandle handle)
{
    if (!internal || handle.id == 0 || handle.id >= MAX_RESOURCES)
        return NULL;
    GLEnvironmentMap* env = &internal->env_map_pool[handle.id];
    return env->active ? env : NULL;
}



static inline GLuint OpenGL_TextureGL(OpenGL_Backend* internal, TextureHandle handle)
{
    if (!internal || handle.id == 0 || handle.id >= MAX_RESOURCES)
        return 0;
    if (!internal->texture_pool[handle.id].active)
        return 0;
    return internal->texture_pool[handle.id].id;
}



// Remaps a [0, 1] Z projection (or proj * view) matrix to OpenGL [-1, 1] clip space (z' = 2*z - w)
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

Renderer* OpenGL_Init(const RenderInitDesc* desc);
void OpenGL_Shutdown(Renderer* r);
void OpenGL_GenerateLightSphere(OpenGL_Backend* internal);
void OpenGL_InitPipelines(OpenGL_Backend* internal);

void OpenGL_SetSettings(Renderer* r, const RendererSettings* settings);
RendererSettings OpenGL_GetSettings(Renderer* r);
void OpenGL_Resize(Renderer* r, uint32_t width, uint32_t height);
void OpenGL_Present(Renderer* r);
void OpenGL_SetVSync(Renderer* r, bool enabled);
bool OpenGL_MakeCurrent(Renderer* r);
void OpenGL_ReleaseCurrent(Renderer* r);





// --- OpenGL Resource Management Functions ---

MeshHandle OpenGL_CreateMesh(Renderer* r, const RenderMeshDesc* desc);
void OpenGL_UpdateMesh(Renderer* r, MeshHandle handle, const RenderMeshUpdate* update);
void OpenGL_DestroyMesh(Renderer* r, MeshHandle mesh);

TextureHandle OpenGL_CreateTexture(Renderer* r, const RenderTextureDesc* desc);
void OpenGL_DestroyTexture(Renderer* r, TextureHandle texture);

EnvironmentMapHandle OpenGL_CreateEnvironmentMap(Renderer* r, const RenderEnvironmentMapDesc* desc);
void OpenGL_DestroyEnvironmentMap(Renderer* r, EnvironmentMapHandle handle);
void OpenGL_DestroyEnvMapInternal(OpenGL_Backend* internal, EnvironmentMapHandle handle);

ShaderHandle OpenGL_CreateShader(Renderer* r, const RenderShaderDesc* desc);
ShaderHandle OpenGL_CompileInternalShader(OpenGL_Backend* internal, const char* name, const char* vertex_src, const char* geom_src, const char* fragment_src);
void OpenGL_DestroyShader(Renderer* r, ShaderHandle shader);
GLint OpenGL_GetCachedUniformLocation(OpenGL_Backend* internal, GLuint program, const char* name);
void OpenGL_BindShaderSlots(GLuint program);
void OpenGL_UploadUBO(OpenGL_Backend* internal, OpenGL_UBOSlot slot, const void* data, size_t size);

MaterialHandle OpenGL_CreateMaterial(Renderer* r, const RenderMaterialDesc* desc);
void OpenGL_UpdateMaterial(Renderer* r, MaterialHandle handle, const RenderMaterialDesc* desc);
void OpenGL_DestroyMaterial(Renderer* r, MaterialHandle handle);

uint8_t* OpenGL_RotatePixels90CW(const uint8_t* src, int w, int h, int c);
uint8_t* OpenGL_RotatePixels90CCW(const uint8_t* src, int w, int h, int c);

RenderTargetHandle OpenGL_CreateRenderTarget(Renderer* r, uint32_t width, uint32_t height);
void OpenGL_ResizeRenderTarget(Renderer* r, RenderTargetHandle target, uint32_t width, uint32_t height);
void OpenGL_DestroyRenderTarget(Renderer* r, RenderTargetHandle target);
uintptr_t OpenGL_GetRenderTargetTexture(Renderer* r, RenderTargetHandle target);
GLuint OpenGL_GetRenderTargetFBO(OpenGL_Backend* internal, RenderTargetHandle target);





// --- OpenGL Shadow Pipeline Functions ---

void OpenGL_BindSSAOTexture(OpenGL_Backend* internal, GLuint program);
void OpenGL_UploadShadowUniforms(OpenGL_Backend* internal, GLuint program, const RenderState* state);
void OpenGL_DrawShadowQueue(OpenGL_Backend* internal, const Matrix4* light_space_matrix);
void OpenGL_ExecuteShadowPass(OpenGL_Backend* internal);





// --- OpenGL Render Pipeline Functions ---

void OpenGL_BindOutputFramebuffer(OpenGL_Backend* internal);
void OpenGL_UploadCommonUniforms(OpenGL_Backend* internal, GLuint program, const RenderState* state);
void OpenGL_UploadLightUniforms(OpenGL_Backend* internal, GLuint program, const RenderState* state);
void OpenGL_UploadDirectionalLightUniforms(OpenGL_Backend* internal, GLuint program, const RenderState* state);
void ExecuteGBufferPass(OpenGL_Backend* internal, uint32_t opaque_count);
void ExecuteDeferredLightingPass(OpenGL_Backend* internal);
void ExecuteSSAOPass(OpenGL_Backend* internal);
void OpenGL_RenderCommandBatch(OpenGL_Backend* internal, uint32_t start_idx, uint32_t end_idx);
void OpenGL_DrawSkybox(OpenGL_Backend* internal);

void OpenGL_DrawWorld(Renderer* r, const RenderWorld* world);
void OpenGL_DrawFrame(Renderer* r, const RenderFrame* frame, RenderFrameResult* out_result);
uint32_t OpenGL_GetProbeResults(Renderer* r, RenderProbeResult* out, uint32_t max_count);

void OpenGL_GetStats(Renderer* r, RenderStats* out);
void OpenGL_StatsInit(OpenGL_Backend* internal);
void OpenGL_StatsShutdown(OpenGL_Backend* internal);





// --- OpenGL Overlay Pipeline Functions ---

void OpenGL_OverlayInit(Renderer* r);
void OpenGL_OverlayShutdown(Renderer* r);
void OpenGL_DrawOverlay(Renderer* r, const OverlayDrawList* list, uint32_t width, uint32_t height);