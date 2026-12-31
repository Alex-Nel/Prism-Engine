#ifndef PHYSICS_BRIDGE_H
#define PHYSICS_BRIDGE_H

#include <stdbool.h>
#include <stdint.h>
#include "core/math_core.h"
#include "collision_filter.h"





// --- Opaque Handles ---

typedef void* PhysicsWorldHandle;
typedef void* PhysicsBodyHandle;





#ifdef __cplusplus
extern "C" {
#endif




// A ray used for raycasting
typedef struct Ray
{
    Vector3 origin;
    Vector3 direction;
} Ray;



// Structure for a hit from a raycast
typedef struct RaycastHit
{
    bool hit;
    uint32_t entity_id; // The ID of the entity hit
    Vector3 point;      // The word coordinate of the impact
    Vector3 normal;     // The direction the hit surface is facing
    float distance;     // How far the ray traveled before hitting an entity
} RaycastHit;



// Enum for a type of force
typedef enum ForceMode
{
    FORCE_MODE_FORCE,
    FORCE_MODE_ACCELERATION,
    FORCE_MODE_IMPULSE,
    FORCE_MODE_VELOCITY_CHANGE
} ForceMode;



// Enum for an event type
typedef enum
{
    PHYS_EVENT_ENTER,
    PHYS_EVENT_EXIT
} PhysEventType;



// Structure for collision event information
typedef struct CollisionEvent
{
    PhysEventType type;
    uint32_t entity_a;
    uint32_t entity_b;
    bool is_trigger_event; // True if either object is a trigger
} CollisionEvent;





// --- World Management ---

/// Creates a Box3D physics world with default gravity `(0, -9.81, 0)`.
PhysicsWorldHandle Physics_InitWorld(void);
/// Advances the simulation by `delta_time` seconds using 4 substeps (no-op if NULL or `<= 0`).
void Physics_StepSimulation(PhysicsWorldHandle world, float delta_time);
/// Updates world gravity and wakes all non-kinematic bodies.
void Physics_SetGravity(PhysicsWorldHandle world, Vector3 gravity);
Vector3 Physics_GetGravity(PhysicsWorldHandle world);
/// Destroys all tracked bodies, frees their owned mesh/hull buffers, and shuts down the physics world.
void Physics_ShutdownWorld(PhysicsWorldHandle world);



// --- Body Creation ---

/// Creates a static box body where `extents` specifies full size `(width, height, depth)`.
PhysicsBodyHandle Physics_CreateBoxCollider(PhysicsWorldHandle world, uint32_t entity_id, Vector3 position, Vector3 extents, bool is_trigger);
PhysicsBodyHandle Physics_CreateSphereCollider(PhysicsWorldHandle world, uint32_t entity_id, Vector3 position, float radius, bool is_trigger);
/// Creates a chunked (250 tris/chunk) static triangle mesh collider.
/// @param vertex_stride Byte stride between vertices; position must be 3 floats at offset 0. Input arrays are copied.
PhysicsBodyHandle Physics_CreateMeshCollider(PhysicsWorldHandle world, uint32_t entity_id, Vector3 position, const void* vertices, int vertex_stride, int vertex_count, const uint32_t* indices, int index_count, bool is_trigger);
/// Creates a convex hull collider from `vertices` (byte stride `vertex_stride`, float3 at offset 0; downsampled to at most 64 vertices).
PhysicsBodyHandle Physics_CreateConvexCollider(PhysicsWorldHandle world, uint32_t entity_id, Vector3 position, const void* vertices, int vertex_stride,int vertex_count, bool is_trigger);
/// Sets `body` to dynamic with the given `mass` (scaled inertia), or static when `mass <= 0`.
void Physics_AddRigidbody(PhysicsWorldHandle world, PhysicsBodyHandle body, float mass);



// --- Data Retrieval ---

Vector3 Physics_GetBodyPosition(PhysicsBodyHandle body);
Quaternion Physics_GetBodyRotation(PhysicsBodyHandle body);
Vector3 Physics_GetBodyScale(PhysicsBodyHandle body);



// --- Set physics properties ---

/// Moves `body` and wakes it (skips deltas `< 0.001` on all axes).
void Physics_SetBodyPosition(PhysicsBodyHandle body, Vector3 position);
/// Rotates `body` and wakes it (skips when `|dot| > 0.999`; zero quaternion becomes identity).
void Physics_SetBodyRotation(PhysicsBodyHandle body, Quaternion rotation);
/// Rescales `body`'s collider shapes from base dimensions and reapplies mass (skips deltas `< 0.001`).
void Physics_SetBodyScale(PhysicsBodyHandle body, Vector3 scale);
void Physics_SetLinearVelocity(PhysicsBodyHandle body, Vector3 velocity);

void Physics_SetDamping(PhysicsBodyHandle body, float linear_drag, float angular_drag);
void Physics_SetGravityState(PhysicsWorldHandle world, PhysicsBodyHandle body, bool use_gravity);
void Physics_SetRotationConstraints(PhysicsBodyHandle body, bool freeze_x, bool freeze_y, bool freeze_z);
/// Switches between kinematic (zeroing velocities) and dynamic body modes.
void Physics_SetKinematicState(PhysicsWorldHandle world, PhysicsBodyHandle body, bool is_kinematic);

/// Updates full box size `(width, height, depth)` scaled by current body scale and reapplies mass.
void Physics_SetBoxExtents(PhysicsBodyHandle body, Vector3 extents);
void Physics_SetSphereRadius(PhysicsBodyHandle body, float radius);
/// Recomputes inertia for `mass` (switches to dynamic if `> 0`, static if `<= 0`).
void Physics_RecalculateMass(PhysicsBodyHandle body, float mass);

/// Applies a force/impulse at the body's center of mass (ignored for static or kinematic bodies).
void Physics_AddForce(PhysicsBodyHandle body, Vector3 force, ForceMode mode);
/// Applies a force/impulse at a world-space point (ignored for static or kinematic bodies).
void Physics_AddForceAtPosition(PhysicsBodyHandle body, Vector3 force, Vector3 world_point, ForceMode mode);



// --- Used for enabling/disabling entities ---

void Physics_SetBodySimulationState(PhysicsWorldHandle world, PhysicsBodyHandle body, bool enable_simulation);
/// Copies up to `max_events` enter/exit events from the last step (sensor/trigger events first, then contacts).
int Physics_GetEvents(PhysicsWorldHandle world, CollisionEvent* out_events, int max_events);
/// Sets category/mask filter bits on up to 16 shapes attached to `body`.
void Physics_SetCollisionFilter(PhysicsWorldHandle world, PhysicsBodyHandle body, CollisionLayer layer, CollisionMask mask);



// --- Functions for raycasts ---

/// Casts a ray (`ray.direction` must be normalized) and writes the closest hit into `out_hit`.
bool Physics_Raycast(PhysicsWorldHandle world, Ray ray, float max_distance, RaycastHit* out_hit, CollisionMask collision_mask, bool hit_triggers);
/// Casts a ray (`ray.direction` must be normalized), deduplicating per entity and sorting nearest-first up to `max_hits`.
int Physics_RaycastAll(PhysicsWorldHandle world, Ray ray, float max_distance, RaycastHit* out_hits, int max_hits, CollisionMask collision_mask, bool hit_triggers);



// --- Functions to delete physics entities ---

/// Destroys the Box3D body, frees owned mesh/hull buffers, and removes it from the world tracking list.
void Physics_DestroyBody(PhysicsWorldHandle world, PhysicsBodyHandle body);



#ifdef __cplusplus
}
#endif

#endif // PHYSICS_BRIDGE_H