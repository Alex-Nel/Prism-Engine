#ifndef FRUSTUM_CORE_H
#define FRUSTUM_CORE_H


#include <stdbool.h>

#include "math_core.h"
#include "mesh_core.h"





/// Plane of a view frustum in Hessian normal form (`dot(normal, p) + distance >= 0` is inside).
typedef struct FrustumPlane
{
    Vector3 normal;
    float distance;
} FrustumPlane;



/// Six-plane view frustum ordered left, right, bottom, top, near, far.
typedef struct Frustum
{
    FrustumPlane planes[6];
} Frustum;





/// Extracts 6 normalized inward-facing frustum planes from a view-projection matrix (clip Z in [0, 1]).
Frustum Frustum_ExtractFromMatrix(Matrix4 vp);

/// Tests whether a local-space AABB transformed by `world_matrix` intersects or lies inside `frustum`.
/// @pre `frustum` must be non-NULL.
/// @note Uses a conservative world-space AABB derived from `local_aabb` and `world_matrix`.
bool Frustum_ContainsAABB(Frustum* frustum, AABB local_aabb, Matrix4 world_matrix);

/// Computes the 8 world-space corners of a camera frustum slice.
/// @param tan_half Tangent of half the vertical field of view (`tan(fov_y / 2)`).
/// @param split_near Distance along `cam_fwd` to the slice near plane.
/// @param split_far Distance along `cam_fwd` to the slice far plane.
/// @param[out] corners Output ordered near (BL, BR, TR, TL) then far (BL, BR, TR, TL).
/// @pre `cam_fwd`, `cam_right`, and `cam_up` should form an orthonormal basis.
void Frustum_BuildSliceCorners(Vector3 cam_pos, Vector3 cam_fwd, Vector3 cam_right, Vector3 cam_up, float aspect, float tan_half, float split_near, float split_far, Vector3 corners[8]);





#endif // FRUSTUM_CORE_H