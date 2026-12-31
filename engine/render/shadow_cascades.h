#ifndef SHADOW_CASCADES_H
#define SHADOW_CASCADES_H



#include "render.h"



#define RENDER_MAX_SHADOW_CASCADES 4        // Compile time size of the shared cascade function. max_shadow_cascades will report the same value
#define SHADOW_MAP_RESOLUTION_DEFAULT 2048



/// Primary camera parameters used to fit directional shadow cascades.
typedef struct ShadowCascadeCamera
{
    Vector3 position;
    Vector3 forward;
    Vector3 right;
    Vector3 up;
    float near_z;
    float far_z;
    float fov;       ///< Vertical field of view in radians.
    float aspect;
} ShadowCascadeCamera;





/// Output cascade matrices, texel sizes, and split distances.
typedef struct ShadowCascadeResult
{
    uint32_t cascade_count;
    Matrix4 light_space_matrices[RENDER_MAX_SHADOW_CASCADES];
    float shadow_texel_world_sizes[RENDER_MAX_SHADOW_CASCADES];
    float cascade_splits[RENDER_MAX_SHADOW_CASCADES - 1];
    float cascade_blend_fraction;
} ShadowCascadeResult;





/// Computes texel-snapped directional shadow matrices and split distances into `out` (no-op if `out` is NULL).
/// Zeroes `out` and defaults `cascade_count = 1`, `cascade_blend_fraction = 0.12f` if `light` or `camera` is NULL.
/// @param shadow_map_resolution Target shadow resolution; 0 uses `SHADOW_MAP_RESOLUTION_DEFAULT`.
/// @note In CSM mode (`shadow_cascade_count > 1`), `camera->near_z <= 0.0001f` is clamped to `0.0001f`.
void Render_ComputeDirectionalCascades(const DirectionalLightData* light, const ShadowCascadeCamera* camera, uint32_t shadow_map_resolution, ShadowCascadeResult* out);





#endif