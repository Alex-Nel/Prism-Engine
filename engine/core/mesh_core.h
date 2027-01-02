#ifndef MESH_CORE_H
#define MESH_CORE_H

#include <stdint.h>
#include <stdbool.h>
#include "math_core.h"
#include "resource_core.h"
#include "animation_core.h"





// Vertex3D struct for geometric data.
typedef struct Vertex3D
{
    Vector3 position;
    Vector3 normal;
    Vector2 uv;
    Vector3 tangent;
} Vertex3D;



// Vertex3D struct for skinned mesh data.
typedef struct Vertex3DSkinned
{
    Vector3 position;
    Vector3 normal;
    Vector2 uv;
    Vector3 tangent;

    int bone_ids[MAX_BONE_INFLUENCE];
    float bone_weights[MAX_BONE_INFLUENCE];
} Vertex3DSkinned;



// Struct for an Axis Aligned Bounding Box
typedef struct AABB
{
    Vector3 min;
    Vector3 max;
} AABB;







// Struct for static mesh data
typedef struct Mesh
{
    char name[MAX_NAME_LENGTH];

    // Mesh Data
    Vertex3D* vertices;
    uint32_t vertex_count;
    uint32_t* indices;
    uint32_t index_count;
    AABB local_bounds;

    // Index in asset manager
    uint32_t id;
    bool active;
    BuiltinAssetId builtin_id;

    // GPU handle
    MeshHandle gpu_handle;
} Mesh;



// Struct for skinned (dynamic) mesh data
typedef struct SkinnedMesh
{
    char name[MAX_NAME_LENGTH];

    // Mesh Data
    Vertex3DSkinned* vertices;
    uint32_t vertex_count;
    uint32_t* indices;
    uint32_t index_count;
    AABB local_bounds;

    // Index in asset manager
    uint32_t id;
    bool active;

    // GPU handle
    MeshHandle gpu_handle;
} SkinnedMesh;





/// Computes an AABB for a skinned mesh in the space of `bone_matrices`.
/// Returns `mesh->local_bounds` (or an inverted `(FLT_MAX, -FLT_MAX)` box if `mesh` is NULL) on missing inputs or 0 vertices.
/// @note Bone IDs outside `[0, MAX_BONES)` are skipped; vertices with total weight `<= 0.0001f` stay unskinned.
AABB SkinnedMesh_ComputePoseAABB(const SkinnedMesh* mesh, const Matrix4* bone_matrices);

/// Computes the bounding box of static vertices; returns a zero box if `vertices` is NULL or `vertex_count == 0`.
AABB Mesh_CalculateAABB(const Vertex3D* vertices, uint32_t vertex_count);

/// Computes the bounding box of skinned vertices; returns a zero box if `vertices` is NULL or `vertex_count == 0`.
AABB SkinnedMesh_CalculateAABB(const Vertex3DSkinned* vertices, uint32_t vertex_count);

/// Scales an AABB's half-extents symmetrically around its center by `factor`.
AABB AABB_InflateFromCenter(AABB bounds, float factor);

/// Computes averaged normalized vertex tangents from triangle UVs, overwriting `vertices[i].tangent`.
/// Falls back to a unit vector orthogonal to `normal` (or `(1,0,0)`) when the accumulated tangent is near zero.
/// No-op if `vertices` or `indices` is NULL; skips triangles with out-of-range indices or degenerate UVs.
void Mesh_CalculateVertexTangents(Vertex3D* vertices, uint32_t vertex_count, const uint32_t* indices, uint32_t index_count);

/// Computes averaged normalized vertex tangents for skinned vertices from triangle UVs, overwriting `tangent`.
/// Falls back to a unit vector orthogonal to `normal` (or `(1,0,0)`) when the accumulated tangent is near zero.
/// No-op if `vertices` or `indices` is NULL; skips triangles with out-of-range indices or degenerate UVs.
void Mesh_CalculateVertexSkinnedTangents(Vertex3DSkinned* vertices, uint32_t vertex_count, const uint32_t* indices, uint32_t index_count);

/// Updates `mesh->local_bounds` from its vertex positions (no-op if `mesh` is NULL or `vertex_count == 0`).
void Mesh_CalculateBounds(Mesh* mesh);

/// Computes area-weighted vertex normals from triangle winding (`edge1 x edge2`), overwriting `vertices[i].normal`.
/// Leaves zero-area vertices as `(0,0,0)`. No-op if `vertices` or `indices` is NULL; skips out-of-range indices.
void Mesh_CalculateNormals(Vertex3D* vertices, uint32_t vertex_count, const uint32_t* indices, uint32_t index_count);





#endif // MESH_CORE_H