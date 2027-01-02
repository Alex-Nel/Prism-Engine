#ifndef RENDER_FRAME_H
#define RENDER_FRAME_H



#include "render.h"
#include "core/resource_core.h"
#include "core/animation_core.h"



#define RENDER_FRAME_BONE_CHUNK_SIZE      16
#define RENDER_FRAME_MAX_VIEWS            8
#define RENDER_FRAME_MAX_ITEMS_PER_VIEW   32768
#define RENDER_FRAME_MAX_DIR_LIGHTS       4
#define RENDER_FRAME_MAX_POINT_LIGHTS     512
#define RENDER_FRAME_MAX_SPOT_LIGHTS      512
#define RENDER_FRAME_MAX_PROBES           16



/// View entry within a `RenderFrame`, referencing a slice of `frame->items`.
typedef struct RenderFrameView
{
    RenderView view;
    
    // Projection parameters let runtime rebuild the matrix for transient resize redraws
    float field_of_view;
    float near_plane;
    float far_plane;

    uint32_t item_start;
    uint32_t item_count;
} RenderFrameView;





/// Self-contained frame snapshot built on the update side and consumed by the renderer.
/// Backing arrays are reused across frames via `RenderFrame_Reset` and released by `RenderFrame_Free`.
typedef struct RenderFrame
{
    uint64_t frame_id;
    uint32_t width;
    uint32_t height;

    DirectionalLightData dir_lights[RENDER_FRAME_MAX_DIR_LIGHTS];
    uint32_t dir_light_count;
    
    PointLightData point_lights[RENDER_FRAME_MAX_POINT_LIGHTS];
    uint32_t point_light_count;
    
    SpotLightData spot_lights[RENDER_FRAME_MAX_SPOT_LIGHTS];
    uint32_t spot_light_count;
    
    ReflectionProbeData reflection_probes[RENDER_FRAME_MAX_PROBES];
    uint32_t reflection_probe_count;
    
    Vector3 shadow_camera_pos;
    Vector3 camera_forward;
    Vector3 camera_right;
    Vector3 camera_up;
    float camera_near;
    float camera_far;
    float camera_fov;
    float camera_aspect;
    
    bool enable_ssao;
    Color global_ambient_color;
    float global_ambient_illumination;
    float gamma;
    float exposure;
    EnvironmentMapHandle env_map;
    bool has_probe_source_env_map;
    EnvironmentMapHandle probe_source_env_map;
    
    // Dynamically backed, slot-owned item buffer (reused across frames)
    RenderItem* items;
    uint32_t item_count;
    uint32_t item_capacity;
    
    // Dynamically backed, pointer-stable bone chunks (0 bytes allocated without skinned meshes)
    Matrix4** bone_chunks;
    const Matrix4** bone_source_keys;
    uint32_t bone_slot_count;
    uint32_t bone_chunk_capacity;
    
    // Dynamically backed, slot-owned view list (reused across frames)
    RenderFrameView* views;
    uint32_t view_count;
    uint32_t view_capacity;
    
    // Slot-owned UI snapshots. Their allocations are reused when the slot is reset.
    OverlayDrawList retained_ui;
    OverlayDrawList immediate_ui;
} RenderFrame;





/// Stats and probe capture status returned for one completed frame.
typedef struct RenderFrameResult
{
    uint64_t frame_id;
    RenderStats stats;
    RenderProbeResult probe_results[RENDER_FRAME_MAX_PROBES];
    uint32_t probe_result_count;
} RenderFrameResult;





/// Resets frame fields and counts while retaining allocated backing buffers for reuse (no-op if NULL).
void RenderFrame_Reset(RenderFrame* frame);

/// Frees all backing buffers owned by `frame` and zeroes the struct (no-op if NULL).
void RenderFrame_Free(RenderFrame* frame);

/// Appends a copy of `item` to `frame->items`, growing capacity as needed (false if NULL or OOM).
bool RenderFrame_PushItem(RenderFrame* frame, const RenderItem* item);

/// Appends a zeroed view slot to `frame->views`, growing capacity as needed (NULL if `frame` is NULL or OOM).
RenderFrameView* RenderFrame_PushView(RenderFrame* frame);

/// Copies (or deduplicates by pointer identity) `MAX_BONES` bone matrices into pointer-stable frame storage.
/// @return Pointer into chunked storage valid until `RenderFrame_Reset`/`RenderFrame_Free`, or NULL on error.
Matrix4* RenderFrame_CopyBones(RenderFrame* frame, const Matrix4* source_bones);

/// Clears extraction-only bone deduplication keys after frame construction completes.
void RenderFrame_ClearBoneKeys(RenderFrame* frame);

/// Populates `out` with pointers and settings referencing `frame`'s lighting arrays (no-op if either is NULL).
void RenderFrame_FillLighting(const RenderFrame* frame, RenderLighting* out);





#endif // RENDER_FRAME_H