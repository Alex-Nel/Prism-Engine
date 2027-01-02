#include "scene.h"





// Sets gravity for this engine and physics engine
void Rigidbody_SetGravity(Entity entity, bool use_gravity)
{
    RigidbodyComponent* rb = Entity_GetRigidbody(entity);
    ColliderComponent* col = Entity_GetCollider(entity);

    if (rb && col && col->physics_handle) 
    {
        rb->use_gravity = use_gravity;    
        
        Physics_SetGravityState(entity.scene->physics_world, col->physics_handle, use_gravity);
    }
}





// Sets an entities rigidbody to kinematic or not
void Rigidbody_SetKinematic(Entity entity, bool is_kinematic)
{
    RigidbodyComponent* rb = Entity_GetRigidbody(entity);
    ColliderComponent* col = Entity_GetCollider(entity);

    if (rb && col && col->physics_handle) 
    {
        rb->is_kinematic = is_kinematic;
        Physics_SetKinematicState(entity.scene->physics_world, col->physics_handle, is_kinematic);
    }
}





// Sets the linear velocity of a rigidbody
void Rigidbody_SetLinearVelocity(Entity entity, Vector3 velocity)
{
    RigidbodyComponent* rb = Entity_GetRigidbody(entity);
    ColliderComponent* col = Entity_GetCollider(entity);

    if (rb && col && col->physics_handle)
    {
        Physics_SetLinearVelocity(col->physics_handle, velocity);
    }
}





// Moves a rigidbody to a specific target position
void Rigidbody_MovePosition(Entity entity, Vector3 position)
{
    if (!Entity_IsValid(entity))
        return;
    
    RigidbodyComponent* rb = Entity_GetRigidbody(entity);
    ColliderComponent* col = Entity_GetCollider(entity);
    Transform* t = Entity_GetTransform(entity);

    if (!rb || !col || !col->physics_handle || !t)
        return;
    
    if (rb->is_kinematic)
    {
        // Kinematic approach: Set the position directly in the physics engine
        Physics_SetBodyPosition(col->physics_handle, position);

        // Update local transform as well
        t->local_position = position;
    }
    else
    {
        // Dynamic approach: calculate the exact velocity needed to travel from current location to the target position in one physics step
        float fixed_dt = Time_FixedDeltaTime();

        if (fixed_dt > 0.0f)
        {
            Vector3 current_pos = Transform_GetGlobalPosition(t);
            Vector3 required_velocity = {
                (position.x - current_pos.x) / fixed_dt,
                (position.y - current_pos.y) / fixed_dt,
                (position.z - current_pos.z) / fixed_dt
            };

            // Push it using physics, it will collide naturally on the way
            Physics_SetLinearVelocity(col->physics_handle, required_velocity);
        }
    }
}





// Adds a force to a rigidbody at its center
void Rigidbody_AddForce(Entity entity, Vector3 force, ForceMode mode)
{
    if (!Entity_IsValid(entity))
        return;
    
    RigidbodyComponent* rb = Entity_GetRigidbody(entity);
    ColliderComponent* col = Entity_GetCollider(entity);

    if (!rb || !col || !col->physics_handle)
        return;
    
    if (!rb->is_active || rb->is_kinematic)
        return;
    
    Physics_AddForce(col->physics_handle, force, mode);
}





// Applies a force or impulse to a rigidbody at a world-space point
void Rigidbody_AddForceAtPosition(Entity entity, Vector3 force, Vector3 world_point, ForceMode mode)
{
    if (!Entity_IsValid(entity))
        return;

    RigidbodyComponent* rb = Entity_GetRigidbody(entity);
    ColliderComponent* col = Entity_GetCollider(entity);
    
    if (!rb || !col || !col->physics_handle)
        return;
    
    if (!rb->is_active || rb->is_kinematic)
        return;
    
    Physics_AddForceAtPosition(col->physics_handle, force, world_point, mode);
}





// Sets the mass of a rigidbody and updates physics
void Rigidbody_SetMass(Entity entity, float mass)
{
    RigidbodyComponent* rb = Entity_GetRigidbody(entity);
    ColliderComponent* col = Entity_GetCollider(entity);
    
    if (!rb) return;
    
    rb->mass = mass;
    
    if (col && col->physics_handle && !rb->is_kinematic && mass > 0.0f)
    {
        Physics_RecalculateMass(col->physics_handle, mass);
    }
}





// Sets the linear and angular drag of a physics body
void Rigidbody_SetDamping(Entity entity, float linear_drag, float angular_drag)
{
    RigidbodyComponent* rb = Entity_GetRigidbody(entity);
    ColliderComponent* col = Entity_GetCollider(entity);

    if (!rb)
        return;

    rb->linear_drag = linear_drag;
    rb->angular_drag = angular_drag;

    if (col && col->physics_handle)
        Physics_SetDamping(col->physics_handle, linear_drag, angular_drag);
}





// Sets the rotational constraints of a physics body
void Rigidbody_SetRotationConstraints(Entity entity, bool freeze_x, bool freeze_y, bool freeze_z)
{
    RigidbodyComponent* rb = Entity_GetRigidbody(entity);
    ColliderComponent* col = Entity_GetCollider(entity);

    if (!rb)
        return;

    rb->freeze_rot_x = freeze_x;
    rb->freeze_rot_y = freeze_y;
    rb->freeze_rot_z = freeze_z;

    if (col && col->physics_handle)
        Physics_SetRotationConstraints(col->physics_handle, freeze_x, freeze_y, freeze_z);
}





// Sets an entities collider with one collision layer and mask (several layers OR'd together)
void Collider_SetLayerAndMask(Entity entity, CollisionLayer layer, CollisionMask mask)
{
    ColliderComponent* c = Entity_GetCollider(entity);
    if (c && c->physics_handle)
    {
        c->collision_layer = layer;
        c->collision_mask = mask;
        Physics_SetCollisionFilter(entity.scene->physics_world, c->physics_handle, layer, mask);
    }
}





// Sets the extents of a box collider
void Collider_SetBoxExtents(Entity entity, Vector3 new_extents)
{
    ColliderComponent* c = Entity_GetCollider(entity);

    if (!c || !c->physics_handle) return;

    if (c->type != COLLIDER_BOX)
    {
        Log_Warning("WARNING: Attempting to set box extents for a non-box collider");
        return;
    }

    c->extents = new_extents;

    Physics_SetBoxExtents(c->physics_handle, new_extents);

    // If this entity has a rigidbody, we must recalculate its mass distribution
    RigidbodyComponent* rb = Entity_GetRigidbody(entity);
    if (rb && !rb->is_kinematic && rb->mass > 0.0f)
    {
        Physics_RecalculateMass(c->physics_handle, rb->mass);
    }
}





// Sets the radius of a sphere collider
void Collider_SetSphereRadius(Entity entity, float new_radius)
{
    ColliderComponent* c = Entity_GetCollider(entity);

    if (!c || !c->physics_handle) return;

    if (c->type != COLLIDER_SPHERE)
    {
        Log_Warning("WARNING: Attempting to set radius for a non-sphere collider");
        return;
    }

    c->radius = new_radius;

    Physics_SetSphereRadius(c->physics_handle, new_radius);

    // Fix the mass
    RigidbodyComponent* rb = Entity_GetRigidbody(entity);
    if (rb && !rb->is_kinematic && rb->mass > 0.0f)
    {
        Physics_RecalculateMass(c->physics_handle, rb->mass);
    }
}





// Sets the scale of a mesh collider
void Collider_SetMeshScale(Entity entity, Vector3 new_scale)
{
    ColliderComponent* c = Entity_GetCollider(entity);

    if (!c || !c->physics_handle) return;

    if (c->type != COLLIDER_MESH)
    {
        Log_Warning("WARNING: Attempting to set mesh scale for a non-mesh collider");
        return;
    }

    // Update the ECS state
    c->mesh_scale = new_scale;

    // Tell physics engine to scale the mesh
    Physics_SetBodyScale(c->physics_handle, new_scale);

    // Mesh colliders should usually be static, but update just in case (undefined bahavior)
    RigidbodyComponent* rb = Entity_GetRigidbody(entity);
    if (rb && !rb->is_kinematic && rb->mass > 0.0f)
    {
        Physics_RecalculateMass(c->physics_handle, rb->mass);
    }
}





// Safely swaps a mesh collider between Convex and Non-Convex at runtime
void Collider_SetConvex(Entity entity, bool is_convex)
{
    if (!Entity_IsValid(entity)) return;

    ColliderComponent* c = &entity.scene->colliders[entity.id];

    // Safety checks
    if (c->type != COLLIDER_MESH) return;
    if (c->is_convex == is_convex) return; // No change needed
    if (!c->mesh_ptr) return;

    // Destroy the old physics body
    if (c->physics_handle)
        Physics_DestroyBody(entity.scene->physics_world, c->physics_handle);

    // Update internal flag
    c->is_convex = is_convex;

    // Rebuild the physics body using the Asset Manager pointers
    Transform* t = &entity.scene->transforms[entity.id];
    
    if (is_convex)
    {
        c->physics_handle = Physics_CreateConvexCollider(
            entity.scene->physics_world, entity.id, t->local_position,
            c->mesh_ptr->vertices, sizeof(Vertex3D), c->mesh_ptr->vertex_count, c->is_trigger
        );
    }
    else
    {
        c->physics_handle = Physics_CreateMeshCollider(
            entity.scene->physics_world, entity.id, t->local_position,
            c->mesh_ptr->vertices, sizeof(Vertex3D), c->mesh_ptr->vertex_count,
            c->mesh_ptr->indices, c->mesh_ptr->index_count, c->is_trigger
        );
    }

    // Restore the base Collider properties
    Physics_SetBodyScale(c->physics_handle, t->local_scale);
    Physics_SetBodyRotation(c->physics_handle, t->local_rotation);
    Physics_SetCollisionFilter(entity.scene->physics_world, c->physics_handle, c->collision_layer, c->collision_mask);

    // Restore the Rigidbody properties (if the entity has one)
    if (entity.scene->component_masks[entity.id] & COMPONENT_RIGIDBODY)
    {
        RigidbodyComponent* rb = &entity.scene->rigidbodies[entity.id];
        
        // Non-convex meshes CANNOT have mass.
        if (!is_convex) 
        {
            Log_Warning("WARNING: Swapping to Non-Convex Mesh. Forcing Rigidbody mass to 0 (Static).");
            rb->mass = 0.0f;
        }

        // Push all the saved states back into the new physics object
        Physics_AddRigidbody(entity.scene->physics_world, c->physics_handle, rb->mass);
        Physics_SetDamping(c->physics_handle, rb->linear_drag, rb->angular_drag);
        Physics_SetGravityState(entity.scene->physics_world, c->physics_handle, rb->use_gravity);
        Physics_SetRotationConstraints(c->physics_handle, rb->freeze_rot_x, rb->freeze_rot_y, rb->freeze_rot_z);
        Physics_SetKinematicState(entity.scene->physics_world, c->physics_handle, rb->is_kinematic);
    }
}





// Rebuilds the mesh collider with a new mesh
void Collider_SetMesh(Entity entity, Mesh* mesh, bool is_convex)
{
    if (!Entity_IsValid(entity))
        return;

    ColliderComponent* c = &entity.scene->colliders[entity.id];

    if (c->type != COLLIDER_MESH)
        return;

    // Destroy the old physics body
    if (c->physics_handle)
        Physics_DestroyBody(entity.scene->physics_world, c->physics_handle);

    // Update internal flag and mesh
    c->is_convex = is_convex;
    c->mesh_ptr = mesh;

    if (!mesh)
    {
        c->physics_handle = NULL;
        return;
    }

    // Rebuild the physics body
    Transform* t = &entity.scene->transforms[entity.id];
    
    if (is_convex)
    {
        c->physics_handle = Physics_CreateConvexCollider(
            entity.scene->physics_world, entity.id, t->local_position,
            c->mesh_ptr->vertices, sizeof(Vertex3D), c->mesh_ptr->vertex_count, c->is_trigger
        );
    }
    else
    {
        c->physics_handle = Physics_CreateMeshCollider(
            entity.scene->physics_world, entity.id, t->local_position,
            c->mesh_ptr->vertices, sizeof(Vertex3D), c->mesh_ptr->vertex_count,
            c->mesh_ptr->indices, c->mesh_ptr->index_count, c->is_trigger
        );
    }

    // Restore the base Collider properties
    Physics_SetBodyScale(c->physics_handle, t->local_scale);
    Physics_SetBodyRotation(c->physics_handle, t->local_rotation);
    Physics_SetCollisionFilter(entity.scene->physics_world, c->physics_handle, c->collision_layer, c->collision_mask);

    // Restore the Rigidbody properties (if the entity has one)
    if (entity.scene->component_masks[entity.id] & COMPONENT_RIGIDBODY)
    {
        RigidbodyComponent* rb = &entity.scene->rigidbodies[entity.id];
        
        // Non-convex meshes cammpt have mass
        if (!is_convex) 
        {
            rb->mass = 0.0f;
        }

        // Push all the saved states back into the new physics object
        Physics_AddRigidbody(entity.scene->physics_world, c->physics_handle, rb->mass);
        Physics_SetDamping(c->physics_handle, rb->linear_drag, rb->angular_drag);
        Physics_SetGravityState(entity.scene->physics_world, c->physics_handle, rb->use_gravity);
        Physics_SetRotationConstraints(c->physics_handle, rb->freeze_rot_x, rb->freeze_rot_y, rb->freeze_rot_z);
        Physics_SetKinematicState(entity.scene->physics_world, c->physics_handle, rb->is_kinematic);
    }
}





// Sets the trigger state of a collider
void Collider_SetTrigger(Entity entity, bool is_trigger)
{
    ColliderComponent* c = Entity_GetCollider(entity);
    
    if (!c || !c->physics_handle)
        return;
    
    c->is_trigger = is_trigger;
    
    // Toggling trigger state requires calling Physics_SetBodySimulationState
    Physics_SetBodySimulationState(entity.scene->physics_world, c->physics_handle, !is_trigger);
}
















// Returns the camera's perspective projection matrix based on its current parameters
Matrix4 Camera_GetProjectionMatrix(CameraComponent* cam)
{
    if (!cam)
        return Matrix4Identity();

    float fov = (cam->fov > 0.0f) ? cam->fov : 60.0f;
    float near_z = (cam->nearZ > 0.0f) ? cam->nearZ : 0.1f;
    float far_z = (cam->farZ > near_z) ? cam->farZ : (near_z + 1000.0f);

    float aspect = 1.0f;

    if (cam->viewport_height > 0)
        aspect = (float)cam->viewport_width / (float)cam->viewport_height;

    float fov_radians = fov * (3.14159265358979323846f / 180.0f);
    return Matrix4Perspective(fov_radians, aspect, near_z, far_z);
}





// Converts a point on the screen into a ray
Ray Camera_ScreenPointToRay(CameraComponent* cam, Transform* cam_transform, float mouse_x, float mouse_y)
{
    // If the cam or transform are not valid, return default ray
    if (!cam || !cam_transform)
        return (Ray) { {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f} };

    
    // Prevent Viewport Division by Zero!
    if (cam->viewport_width == 0 || cam->viewport_height == 0) 
        return (Ray){ Transform_GetGlobalPosition(cam_transform), {0.0f, 0.0f, 1.0f} };

    // Convert Screen Coordinates to Normalized Device Coordinates
    // Assuming (0,0) is top-left of the window
    float x = (2.0f * (mouse_x - (float)cam->viewport_x)) / (float)cam->viewport_width - 1.0f;
    float y = 1.0f - (2.0f * (mouse_y - (float)cam->viewport_y)) / (float)cam->viewport_height;

    // Clip Space
    Vector4 near_clip = { x, y, 0.0001f, 1.0f }; 
    Vector4 far_clip  = { x, y, 0.9999f, 1.0f };
    
    // Eye Space (Reverse the Projection)
    Matrix4 proj = Camera_GetProjectionMatrix(cam);
    Matrix4 inv_proj = Matrix4Inverse(proj);
    Vector3 cam_pos = Transform_GetGlobalPosition(cam_transform);
    Matrix4 view_matrix = Matrix4CreateView(cam_pos, Transform_GetGlobalRotation(cam_transform));
    Matrix4 inv_view = Matrix4Inverse(view_matrix); // Restore Inverse View!
    
    // 4. Unproject Near Point
    Vector4 near_eye = Matrix4MultiplyVector4(inv_proj, near_clip);
    if (near_eye.w != 0.0f) {
        near_eye.x /= near_eye.w; near_eye.y /= near_eye.w; near_eye.z /= near_eye.w; near_eye.w = 1.0f;
    }
    Vector4 near_world = Matrix4MultiplyVector4(inv_view, near_eye);

    // 5. Unproject Far Point
    Vector4 far_eye = Matrix4MultiplyVector4(inv_proj, far_clip);
    if (far_eye.w != 0.0f) {
        far_eye.x /= far_eye.w; far_eye.y /= far_eye.w; far_eye.z /= far_eye.w; far_eye.w = 1.0f;
    }
    Vector4 far_world = Matrix4MultiplyVector4(inv_view, far_eye);

    // 6. Direction = Far - Near
    Vector3 ray_dir = {
        far_world.x - near_world.x,
        far_world.y - near_world.y,
        far_world.z - near_world.z
    };
    
    return (Ray){ cam_pos, Vector3Normalize(ray_dir) };
}





// Converts a 3D world position into a 2D pixel coordinate on the screen
Vector2 Camera_WorldToScreenPoint(CameraComponent* cam, Transform* cam_transform, Vector3 world_pos)
{
    // If the cam or transform are not valid, return default ray
    if (!cam || !cam_transform)
        return (Vector2){ 0.0f, 0.0f };

    // Prevent Viewport Division by Zero!
    if (cam->viewport_width == 0 || cam->viewport_height == 0) 
        return (Vector2){ 0.0f, 0.0f };

    // 1. Generate the exact View Matrix the renderer uses
    Vector3 cam_pos = Transform_GetGlobalPosition(cam_transform);
    Matrix4 view_matrix = Matrix4CreateView(cam_pos, Transform_GetGlobalRotation(cam_transform));
    
    // 2. Transform World to Eye Space
    Vector4 clip_space = {world_pos.x, world_pos.y, world_pos.z, 1.0f};
    clip_space = Matrix4MultiplyVector4(view_matrix, clip_space);

    // 3. Transform Eye to Clip Space
    Matrix4 proj = Camera_GetProjectionMatrix(cam);
    clip_space = Matrix4MultiplyVector4(proj, clip_space);

    // 4. Frustum Culling 
    // If w is less than a tiny positive number, it is touching the camera lens or behind it!
    if (clip_space.w < 0.0001f)
        return (Vector2){ -9999.0f, -9999.0f };

    // 5. Perspective Divide (Normalized Device Coordinates: -1 to 1)
    Vector3 ndc;
    ndc.x = clip_space.x / clip_space.w;
    ndc.y = clip_space.y / clip_space.w;
    
    // 6. Convert NDC to Screen Pixels
    Vector2 screen_pos;
    screen_pos.x = (float)cam->viewport_x + ((ndc.x + 1.0f) / 2.0f) * (float)cam->viewport_width;
    screen_pos.y = (float)cam->viewport_y + ((1.0f - ndc.y) / 2.0f) * (float)cam->viewport_height;

    return screen_pos;
}





// Sets the FOV of a camera
void Camera_SetFOV(CameraComponent* cam, float FOV)
{
    if (!cam)
        return;

    cam->fov = FOV;
}





// Sets the normalized viewport rectangle in [0, 1] with (0, 0) at top-left
void Camera_SetViewportRect(CameraComponent* cam, float x, float y, float width, float height)
{
    if (!cam)
        return;

    if (x < 0.0f) x = 0.0f;
    if (x > 1.0f) x = 1.0f;
    if (y < 0.0f) y = 0.0f;
    if (y > 1.0f) y = 1.0f;
    
    if (width < 0.0f) width = 0.0f;
    if (width > 1.0f) width = 1.0f;
    if (height < 0.0f) height = 0.0f;
    if (height > 1.0f) height = 1.0f;
    
    cam->viewport_rect_x = x;
    cam->viewport_rect_y = y;
    cam->viewport_rect_width = width;
    cam->viewport_rect_height = height;
}






// Sets the culling mask of a camera
void Camera_SetCullingMask(CameraComponent* cam, uint32_t mask)
{
    if (!cam)
        return;

    cam->culling_masks = mask;
}





// Gets the culling mask of a camera
uint32_t Camera_GetCullingMask(CameraComponent* cam)
{
    if (!cam)
        return 0;

    return cam->culling_masks;
}





// Adds a layer to a camera's culling mask
void Camera_AddLayerToMask(CameraComponent* cam, uint8_t layer_index)
{
    if (!cam || layer_index >= 32)
        return;

    cam->culling_masks |= (1u << layer_index);
}





// Removes a layer from a camera's culling mask
void Camera_RemoveLayerFromMask(CameraComponent* cam, uint8_t layer_index)
{
    if (!cam || layer_index >= 32)
        return;

    cam->culling_masks &= ~(1u << layer_index);
}





// Checks if a camera's culling mask includes a specific layer
bool Camera_HasCullingLayer(CameraComponent* cam, uint8_t layer_index)
{
    if (!cam || layer_index >= 32)
        return false;

    return (cam->culling_masks & (1u << layer_index)) != 0;
}















// Sets a mesh a mesh renderer will hold
void MeshRenderer_SetMesh(MeshRendererComponent* r, Mesh* mesh)
{
    if (!r || !mesh)
        return;

    r->mesh = mesh;
}





// Sets the specific material slot with a chosen material
void MeshRenderer_SetMaterial(MeshRendererComponent* r, Material* material)
{
    if (!r)
        return;

    r->material = material;
}















// Sets a mesh a mesh renderer will hold
void SkinnedMeshRenderer_SetMesh(SkinnedMeshRendererComponent* r, SkinnedMesh* mesh)
{
    if (!r || !mesh)
        return;

    r->mesh = mesh;
}





// Sets the specific material slot with a chosen material
void SkinnedMeshRenderer_SetMaterial(SkinnedMeshRendererComponent* r, Material* material)
{
    if (!r || !material)
        return;

    r->material = material;
}





// Sets the entity with an animator component that this mesh will follow
void SkinnedMeshRenderer_SetRootAnimator(SkinnedMeshRendererComponent* r, Entity root)
{
    if (!r || !Entity_IsValid(root))
        return;

    r->root_animator_entity_id = root.id;
}















// Sets the skeleton of an animator component
void Animator_SetSkeleton(Entity entity, Skeleton* skeleton)
{
    AnimatorComponent* anim = Entity_GetAnimator(entity);
    if (!anim)
        return;
    
    anim->skeleton = skeleton;
    anim->current_time_ticks = 0.0f; // Reset time to be safe
    
    // Reset matrices
    for (int i = 0; i < MAX_BONES; i++)
        anim->final_bone_matrices[i] = Matrix4Identity();
}





// Sets the animation clip of an animator component
void Animator_SetClip(Entity entity, AnimationClip* clip)
{
    AnimatorComponent* anim = Entity_GetAnimator(entity);
    if (!anim)
        return;
    
    anim->current_clip = clip;
    anim->current_time_ticks = 0.0f; // Reset time to avoid out-of-bounds reading
}















// Adds a point to a line renderer
void LineRenderer_AddPoint(LineRendererComponent* line, Vector3 point)
{
    if (!line || !line->is_active)
        return;

    if (line->point_count < MAX_LINE_POINTS)
        line->points[line->point_count++] = point;
}





// Clears all the points in a line renderer
void LineRenderer_ClearPoints(LineRendererComponent* line)
{
    if (!line || !line->is_active)
        return;

    line->point_count = 0;
}





// Sets a point in the line renderer to a specific Vector3
void LineRenderer_SetPoint(LineRendererComponent* line, uint32_t index, Vector3 point)
{
    if (!line || !line->is_active || index >= line->point_count)
        return;

    line->points[index] = point;
}





// Gets a specific point from a line renderer
Vector3 LineRenderer_GetPoint(LineRendererComponent* line, uint32_t index)
{
    if (!line || !line->is_active || index >= line->point_count)
        return (Vector3){0,0,0};

    return line->points[index];
}





// Sets all point of a line renderer to a given array
void LineRenderer_SetPoints(LineRendererComponent* line, Vector3* points, uint32_t count)
{
    if (!line || !line->is_active || !points)
        return;
     
    if (count > MAX_LINE_POINTS)
        line->point_count = MAX_LINE_POINTS;
    else
        line->point_count = count;
    
    for (uint32_t i = 0; i < line->point_count; i++)
        line->points[i] = points[i];
}















// Sets the sprite of a sprite renderer
void SpriteRenderer_SetSprite(SpriteRendererComponent* comp, Texture* sprite)
{
    if (!comp || !sprite)
        return;

    AssetManager* am = comp->entity.scene ? comp->entity.scene->asset_manager : NULL;

    Material* mat = comp->material;
    if (!mat)
    {
        comp->material = Asset_CreateMaterial(am, "DefaultSpriteMat", sprite, NULL);
        return;
    }
    else
    {
        mat->albedo_texture = sprite;
        Asset_SyncMaterialGPU(am, mat);
    }
}















// Frees the GPU mesh and material owned by a text renderer
void TextRenderer_ReleaseResources(Entity entity)
{
    if (!Entity_IsValid(entity))
        return;

    TextRendererComponent* text = &entity.scene->text_renderers[entity.id];
    AssetManager* am = entity.scene->asset_manager;
    
    if (am)
    {
        if (text->dynamic_mesh)
            Asset_UnloadMesh(am, text->dynamic_mesh);
        if (text->material)
            Asset_UnloadMaterial(am, text->material);
    }
    
    text->dynamic_mesh = NULL;
    text->material = NULL;
    text->layout_hash = 0;
}















// Marks a reflection probe as dirty
void ReflectionProbe_MarkDirty(ReflectionProbeComponent* probe)
{
    if (!probe)
        return;

    probe->revision++;
    if (probe->revision == 0)
        probe->revision = 1;

    probe->dirty = true;
    probe->captured = false;
}





// Sets the box extents of a reflection probe
void ReflectionProbe_SetBoxExtents(ReflectionProbeComponent* probe, Vector3 extents)
{
    if (!probe)
        return;

    probe->box_extents.x = extents.x > 0.001f ? extents.x : 0.001f;
    probe->box_extents.y = extents.y > 0.001f ? extents.y : 0.001f;
    probe->box_extents.z = extents.z > 0.001f ? extents.z : 0.001f;
    ReflectionProbe_MarkDirty(probe);
}





// Sets the blend distance of a reflection probe
void ReflectionProbe_SetBlendDistance(ReflectionProbeComponent* probe, float blend_distance)
{
    if (!probe)
        return;

    probe->blend_distance = blend_distance > 0.0f ? blend_distance : 0.0f;
    ReflectionProbe_MarkDirty(probe);
}





// Sets the priority of a reflection probe
void ReflectionProbe_SetPriority(ReflectionProbeComponent* probe, int32_t priority)
{
    if (!probe)
        return;

    probe->priority = priority;
    ReflectionProbe_MarkDirty(probe);
}





// Sets the capture resolution of a reflection probe
void ReflectionProbe_SetCaptureResolution(ReflectionProbeComponent* probe, uint32_t resolution)
{
    if (!probe)
        return;

    if (resolution < 32) resolution = 32;
    if (resolution > 512) resolution = 512;

    probe->capture_resolution = resolution;
    ReflectionProbe_MarkDirty(probe);
}