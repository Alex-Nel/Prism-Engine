#ifndef RENDER_STRUCTURES_H
#define RENDER_STRUCTURES_H



#include "core/math_core.h"
#include "core/resource_core.h"
#include "core/mesh_core.h"
#include "core/color_core.h"

#include <stdint.h>
#include <stdbool.h>



/// Sentinel value for invalid GPU resource handles.
#define RENDER_INVALID_HANDLE 0





// ------------------------
// --- Light Structures ---
// ------------------------



/// Snapshot of a directional light submitted to the renderer.
typedef struct DirectionalLightData
{
    Vector3 direction;
    Color color;
    float intensity;
    float ambient_strength;
    float shadow_box_size;
    uint8_t shadow_cascade_count;   ///< 1 = single shadow map; > 1 = cascaded shadow maps (clamped by settings).
    float shadow_max_distance;      ///< Maximum shadow range from the camera (CSM only).
    float cascade_split_lambda;     ///< Split blend: 0 = uniform, 1 = logarithmic, 0.5 = practical.
    float cascade_blend_fraction;   ///< Fraction (0..1) of the previous slice cross-faded at each split (CSM only).
    bool casts_shadows;
} DirectionalLightData;





/// Snapshot of a point light submitted to the renderer.
typedef struct PointLightData
{
    Vector3 position;
    Color color;
    float intensity;
    float constant;
    float linear;
    float quadratic;
    bool casts_shadows;
} PointLightData;





/// Snapshot of a spot light submitted to the renderer.
typedef struct SpotLightData
{
    Vector3 position;
    Vector3 direction;
    Color color;
    float intensity;
    float constant;
    float linear;
    float quadratic;
    float inner_cut_off;
    float outer_cut_off;
    bool casts_shadows;
} SpotLightData;















// -------------------------------
// --- Render Probe Structures ---
// -------------------------------



/// Input snapshot of a local IBL reflection probe volume.
typedef struct ReflectionProbeData
{
    uint32_t entity_id;
    Vector3 position;
    Vector3 box_extents;
    float blend_distance;
    int32_t priority;
    uint32_t capture_resolution;
    uint32_t revision;
} ReflectionProbeData;





/// Capture status returned after `DrawWorld` (valid until the next `DrawWorld` call).
typedef struct RenderProbeResult
{
    uint32_t entity_id;
    uint32_t revision;
    EnvironmentMapHandle environment;
    bool captured;
    bool dirty;
} RenderProbeResult;















// -------------------------------------
// --- Structures for mesh resources ---
// -------------------------------------



/// Vertex layout selector for mesh resources.
typedef enum RenderVertexFormat
{
    RENDER_VERTEX_STATIC = 0,
    RENDER_VERTEX_SKINNED = 1
} RenderVertexFormat;





/// Buffer update usage hint for mesh resources.
typedef enum RenderMeshUsage
{
    RENDER_MESH_STATIC = 0,
    RENDER_MESH_DYNAMIC = 1
} RenderMeshUsage;





/// Descriptor used to create a GPU mesh.
typedef struct RenderMeshDesc
{
    RenderVertexFormat vertex_format;
    RenderMeshUsage usage;
    const void* vertices;         ///< `Vertex3D*` or `Vertex3DSkinned*`; NULL for empty dynamic meshes.
    uint32_t vertex_count;
    const uint32_t* indices;
    uint32_t index_count;
    uint32_t max_vertices;        ///< Dynamic buffer capacity; 0 defaults to `vertex_count`.
    uint32_t max_indices;
} RenderMeshDesc;





/// Updated vertex and index buffers passed to `Render_UpdateMesh`.
typedef struct RenderMeshUpdate
{
    const void* vertices;
    uint32_t vertex_count;
    const uint32_t* indices;
    uint32_t index_count;
} RenderMeshUpdate;










// ----------------------------------------
// --- Structures for texture resources ---
// ----------------------------------------



/// Dimensionality/type of a GPU texture resource.
typedef enum RenderTextureType
{
    RENDER_TEXTURE_2D = 0,
    RENDER_TEXTURE_CUBE = 1
} RenderTextureType;





/// Pixel format of a GPU texture resource.
typedef enum RenderPixelFormat
{
    RENDER_FORMAT_R8 = 0,
    RENDER_FORMAT_RG8,
    RENDER_FORMAT_RGB8,
    RENDER_FORMAT_RGBA8,
    RENDER_FORMAT_RGB16F,
    RENDER_FORMAT_RGBA16F
} RenderPixelFormat;





/// Sampling filter mode for texture minification or magnification.
typedef enum RenderTextureFilter
{
    RENDER_FILTER_DEFAULT = 0,    ///< Backend default (OpenGL: 1x1 nearest, else linear with mipmaps).
    RENDER_FILTER_NEAREST,
    RENDER_FILTER_LINEAR
} RenderTextureFilter;





/// Descriptor used to create a GPU 2D or cubemap texture.
typedef struct RenderTextureDesc
{
    RenderTextureType type;
    RenderPixelFormat format;
    uint32_t width;
    uint32_t height;
    RenderTextureFilter min_filter;
    RenderTextureFilter mag_filter;
    const void* pixels;               ///< 2D texel data (`uint8_t` or `float`).
    const void* cube_faces[6];        ///< Cubemap faces ordered right, left, top, bottom, front, back.
} RenderTextureDesc;










// ---------------------------------------
// --- Structures for shader resources ---
// ---------------------------------------



/// Format of shader code passed to `Render_CreateShader`.
typedef enum RenderShaderFormat
{
    RENDER_SHADER_GLSL_SOURCE = 0,
    RENDER_SHADER_SPIRV = 1
} RenderShaderFormat;





/// Descriptor used to compile and link a GPU shader program.
typedef struct RenderShaderDesc
{
    RenderShaderFormat format;
    const void* vertex_code;
    uint32_t vertex_size;         ///< Byte length; 0 treats code as a null-terminated string.
    const void* fragment_code;
    uint32_t fragment_size;
} RenderShaderDesc;










// -----------------------------------------
// --- Structures for material resources ---
// -----------------------------------------



/// CPU-side material description uploaded to the backend.
typedef struct RenderMaterialDesc
{
    ShaderHandle shader;          ///< 0 selects the default PBR path.
    TextureHandle albedo;
    TextureHandle normal;
    TextureHandle metallic;
    TextureHandle roughness;
    TextureHandle ao;
    MaterialProperties properties;
} RenderMaterialDesc;










// ----------------------------------------
// --- Structures for Env Map resources ---
// ----------------------------------------



/// Descriptor used to create a GPU environment map (full IBL or skybox-only).
typedef struct RenderEnvironmentMapDesc
{
    const float* hdr_pixels;   ///< If non-NULL, bakes skybox + IBL from RGB float equirectangular pixels.
    uint32_t width;
    uint32_t height;
    TextureHandle skybox;      ///< If `hdr_pixels` is NULL, wraps this cubemap as skybox-only.
} RenderEnvironmentMapDesc;















// -------------------------------------------
// --- Structures for Rendering Submission ---
// -------------------------------------------



/// Attachment clear mask applied before drawing a view.
typedef enum RenderClearFlags
{
    RENDER_CLEAR_NONE    = 0,
    RENDER_CLEAR_COLOR   = 1 << 0,
    RENDER_CLEAR_DEPTH   = 1 << 1,
    RENDER_CLEAR_STENCIL = 1 << 2
} RenderClearFlags;





/// Flags controlling how a submitted `RenderItem` is rendered.
enum
{
    RENDER_ITEM_TRANSPARENT     = 1u << 0,
    RENDER_ITEM_CAST_SHADOWS    = 1u << 1,
    RENDER_ITEM_RECEIVE_SHADOWS = 1u << 2,
    RENDER_ITEM_PROBE_CAPTURE   = 1u << 3,
    RENDER_ITEM_UNLIT           = 1u << 4,  ///< Forward only: outputs `albedo * tint` with no lighting or tone mapping.
    RENDER_ITEM_SDF_ALPHA       = 1u << 5   ///< Forward only: albedo alpha is a signed distance field (SDF fonts).
};





/// Opaque handle to an offscreen render target (0 = default framebuffer).
typedef struct RenderTargetHandle
{ 
    uint32_t id;
} RenderTargetHandle;





/// Single drawable submitted to the renderer for a view.
typedef struct RenderItem
{
    MeshHandle mesh;
    MaterialHandle material;
    Matrix4 transform;
    AABB local_bounds;            ///< Mesh-space axis-aligned bounding box.
    Matrix4* bone_matrices;       ///< NULL if static; must stay valid for the `DrawWorld`/`DrawFrame` call.
    Color color;
    float depth_distance;         ///< Distance used for back-to-front transparent sorting.
    uint32_t flags;
} RenderItem;





/// Camera viewport, matrices, clear settings, and output target for a view.
typedef struct RenderView
{
    uint32_t window_width;
    uint32_t window_height;

    uint32_t viewport_x;           ///< Top-left X in output pixels.
    uint32_t viewport_y;           ///< Top-left Y in output pixels.
    uint32_t viewport_width;       ///< Sub-viewport width in output pixels (0 defaults to full output width).
    uint32_t viewport_height;      ///< Sub-viewport height in output pixels (0 defaults to full output height).

    Matrix4 view_matrix;
    Matrix4 projection_matrix;
    Vector3 camera_pos;
    
    RenderClearFlags clear_flags;
    Color clear_color;

    bool has_env_map;              ///< Whether this view draws the environment (skybox / IBL). Overlay cameras often disable this.

    RenderTargetHandle target;     ///< Output target; 0 targets the default framebuffer.
} RenderView;





/// Lighting, probe, environment, and post-processing inputs for a view.
typedef struct RenderLighting
{
    Vector3 shadow_camera_pos;
    Vector3 camera_forward;
    Vector3 camera_right;
    Vector3 camera_up;
    float camera_near;
    float camera_far;
    float camera_fov;
    float camera_aspect;
    
    DirectionalLightData* dir_lights;
    uint32_t dir_light_count;
    
    PointLightData* point_lights; 
    uint32_t point_light_count;

    SpotLightData* spot_lights; 
    uint32_t spot_light_count;

    const ReflectionProbeData* reflection_probes;
    uint32_t reflection_probe_count;

    bool enable_ssao;
    Color global_ambient_color;
    float global_ambient_illumination;
    float gamma;
    float exposure;

    EnvironmentMapHandle env_map;
    bool has_probe_source_env_map;
    EnvironmentMapHandle probe_source_env_map;
} RenderLighting;





/// View snapshot submitted to `Render_DrawWorld`.
/// Caller pointers (items and bone matrices) must stay valid for the duration of the call; the backend copies them into internal storage.
typedef struct RenderWorld
{
    RenderView view;
    RenderLighting lighting;
    const RenderItem* items;
    uint32_t item_count;
} RenderWorld;















// -------------------------
// --- Renderer Settings ---
// -------------------------



/// Renderer configuration and quality/budget policy.
typedef struct RendererSettings
{
    bool enable_ssao;               ///< Enable screen space ambient occlusion.
    bool enable_shadows;            ///< Enable shadow mapping.
    bool enable_lighting;           ///< Enable the deferred lighting pass.
    bool enable_skybox;             ///< Enable skybox rendering.
    bool enable_transparency;       ///< Enable the forward transparent pass.
    bool wireframe_mode;            ///< Render opaque geometry in wireframe mode.

    uint32_t shadow_map_resolution; ///< Directional cascade shadow map size (e.g. 1024, 2048, 4096).
    float resolution_scale;         ///< Internal render scale; positive values clamp to 0.25–1.0, 0 preserves current.
    float gamma;                    ///< Display gamma (default 2.2f).
    float exposure;                 ///< Tone-mapping exposure multiplier (default 1.0f).

    uint32_t max_draw_items;
    uint32_t max_shadow_cascades;
    uint32_t max_reflection_probes;
    uint32_t max_active_local_lights; ///< Combined point/spot light budget per view (0 = unlimited).
} RendererSettings;















// -------------------------------------
// --- Structures for Renderer stats ---
// -------------------------------------

/// GPU timer categories. Timings may describe an older frame than CPU counters because OpenGL query results are read asynchronously.
typedef enum RenderTimedPass
{
    RENDER_TIMED_PASS_DIRECTIONAL_SHADOWS = 0,
    RENDER_TIMED_PASS_SPOT_SHADOWS,
    RENDER_TIMED_PASS_POINT_SHADOWS,
    RENDER_TIMED_PASS_REFLECTION_PROBES,
    RENDER_TIMED_PASS_GBUFFER,
    RENDER_TIMED_PASS_SSAO,
    RENDER_TIMED_PASS_LIGHTING,
    RENDER_TIMED_PASS_TRANSPARENT,
    RENDER_TIMED_PASS_COUNT
} RenderTimedPass;





/// Renderer counters and latest resolved GPU timings for a frame.
typedef struct RenderStats
{
    uint64_t frame_id;
    uint64_t gpu_timing_frame_id;
    uint32_t view_count;
    uint32_t items_submitted;
    uint32_t opaque_items;
    uint32_t transparent_items;
    uint32_t draw_calls;
    uint64_t triangles;
    uint32_t frustum_culled_items;
    uint32_t local_lights_considered;
    uint32_t active_point_lights;
    uint32_t active_spot_lights;
    uint32_t dropped_local_lights;
    double gpu_time_ms[RENDER_TIMED_PASS_COUNT];
    bool gpu_time_valid[RENDER_TIMED_PASS_COUNT];
} RenderStats;





#endif // RENDER_STRUCTURES_H