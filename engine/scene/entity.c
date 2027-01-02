#include "scene.h"



// Creates an entity with a name
Entity Entity_Create(Scene* scene, const char* name)
{
    if (!scene)
        return (Entity){ENTITY_NONE, NULL};

    // Finds the first available spot in the entity pool
    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (scene->component_masks[i] == COMPONENT_NONE)
        {
            Entity new_entity = {i, scene};

            if (name != NULL && name[0] != '\0')
                Entity_SetName(new_entity, name);
            else
                Entity_SetName(new_entity, "New Entity");
            

            // Adds the default transform
            Entity_AddTransform(new_entity);

            // Set the entity active in the scene
            scene->is_active_self[new_entity.id] = true;
            scene->is_active_in_hierarchy[new_entity.id] = true;
            scene->layer_masks[new_entity.id] = DEFAULT_ENTITY_LAYER_MASK;

            return new_entity;
        }
    }
    
    // Scene is full, return NULL entity
    return (Entity){ENTITY_NONE, NULL}; 
}





// Adds an entity to the delete queue to be destroyed
void Entity_Destroy(Entity entity)
{
    if (!Entity_IsValid(entity)) return;

    Scene* scene = entity.scene;
    uint32_t id = entity.id;

    // Prevent double-queueing
    if (scene->is_pending_destroy[id])
        return;
    
    // Add to the queue
    scene->entities_to_destroy[scene->destroy_count++] = id;
    scene->is_pending_destroy[id] = true;

    Entity_SetActive(entity, false);

    // Recursively add all children
    uint32_t child_buffer[MAX_ENTITIES];
    uint32_t child_count = Entity_GetChildren(entity, child_buffer, MAX_ENTITIES, true);

    for (uint32_t i = 0; i < child_count; i++)
    {
        uint32_t child_id = child_buffer[i];

        if (!scene->is_pending_destroy[child_id])
        {
            scene->entities_to_destroy[scene->destroy_count++] = child_id;
            scene->is_pending_destroy[child_id] = true;
            Entity_SetActive((Entity){child_id, scene}, false);
        }
    }
}





// Returns if the entity is valid 
bool Entity_IsValid(Entity entity)
{
    // It is valid if the scene pointer is not null AND the mask is not NONE
    return (entity.scene != NULL) && (entity.id != ENTITY_NONE) && (entity.id < MAX_ENTITIES);
}





// Sets the parent of one entity to a specified entity
void Entity_SetParent(Entity child, Entity parent)
{
    // Make sure both entities are in the scene and are not the same
    if (!Entity_IsValid(child) || !Entity_IsValid(parent)) return;
    if (child.id == parent.id) return;

    // Prevent cycles by ensuring parent is not a descendant of child
    uint32_t walk = parent.id;
    while (walk != ENTITY_NONE && walk < MAX_ENTITIES)
    {
        if (walk == child.id)
            return;
        walk = child.scene->transforms[walk].parent_id;
    }

    Transform* child_t = &child.scene->transforms[child.id];
    Transform* parent_t = &parent.scene->transforms[parent.id];

    // Detach from old parent
    Entity_RemoveParent(child);

    // Attach to new parent
    child_t->parent_id = parent.id;
    child_t->next_sibling_id = ENTITY_NONE;
    child_t->prev_sibling_id = ENTITY_NONE;

    if (parent_t->first_child_id != ENTITY_NONE)
    {
        // If the parent already has children, find it's youngest sibling
        uint32_t current_sibling_id = parent_t->first_child_id;
        Transform* current_sibling = &child.scene->transforms[current_sibling_id];
        
        // Continue until one entity has no "next" sibling
        while (current_sibling->next_sibling_id != ENTITY_NONE)
        {
            current_sibling_id = current_sibling->next_sibling_id;
            current_sibling = &child.scene->transforms[current_sibling_id];
        }
        
        // Place child at the end of the line
        current_sibling->next_sibling_id = child.id;
        child_t->prev_sibling_id = current_sibling_id;
        
    }
    else
    {
        // The parent has no children.
        parent_t->first_child_id = child.id;
    }

    // Make sure to rebuild the matrix since the space just changed
    child_t->is_dirty = true;
    RectTransform_MarkDirty(child);
}





// Returns the parent of an entity
Entity Entity_GetParent(Entity entity)
{
    if (!Entity_IsValid(entity))
        return (Entity){ ENTITY_NONE, NULL };
    
    Transform* t = &entity.scene->transforms[entity.id];

    if (t->parent_id == ENTITY_NONE)
        return (Entity){ ENTITY_NONE, NULL };
    else
        return (Entity){ t->parent_id, entity.scene };
}





// Remove the parent from an entity
void Entity_RemoveParent(Entity child)
{
    if (!Entity_IsValid(child)) return;
    
    Transform* child_t = &child.scene->transforms[child.id];
    
    // If it already has no parent, return
    if (child_t->parent_id == ENTITY_NONE) return; 

    // Keep the entity at the same global position
    child_t->local_position = Transform_GetGlobalPosition(child_t);
    child_t->local_rotation = Transform_GetGlobalRotation(child_t);
    child_t->local_scale = Transform_GetGlobalScale(child_t);

    Transform* old_parent_t = &child.scene->transforms[child_t->parent_id];
    
    // Change the parents oldest child
    if (old_parent_t->first_child_id == child.id)
        old_parent_t->first_child_id = child_t->next_sibling_id;
    
    // Stitch the siblings together to close the gap
    if (child_t->prev_sibling_id != ENTITY_NONE)
        child.scene->transforms[child_t->prev_sibling_id].next_sibling_id = child_t->next_sibling_id;
    if (child_t->next_sibling_id != ENTITY_NONE)
        child.scene->transforms[child_t->next_sibling_id].prev_sibling_id = child_t->prev_sibling_id;

    // Remove parent and sibling IDs from the entity
    child_t->parent_id = ENTITY_NONE;
    child_t->next_sibling_id = ENTITY_NONE;
    child_t->prev_sibling_id = ENTITY_NONE;

    // Rebuild world matrix
    child_t->is_dirty = true;
    RectTransform_MarkDirty(child);
}





// Set an entity to active or inactive
void Entity_SetActive(Entity entity, bool active)
{
    if (!Entity_IsValid(entity)) return;
    
    // Don't do anything if the new state is the same as the old
    if (entity.scene->is_active_self[entity.id] == active) return; 

    entity.scene->is_active_self[entity.id] = active;
    
    // Flag the transform as dirty to make the Scene Graph re-evaluate its transform + children
    Transform* t = Entity_GetTransform(entity);
    if (t) t->is_dirty = true;
    RectTransform_MarkDirty(entity);

    // Update the physics state if it has a collider
    if (entity.scene->component_masks[entity.id] & COMPONENT_COLLIDER)
    {
        ColliderComponent* c = &entity.scene->colliders[entity.id];
        if (c->physics_handle)
        {
            Physics_SetBodySimulationState(entity.scene->physics_world, c->physics_handle, active);
        }
    }
}





// Instantiates a 3D model as a hierarchy of child entities
void Entity_AddModel(Entity parent, Model* model)
{
    if (!Entity_IsValid(parent) || !model)
        return;


    // If the model is only a single mesh, just attach it to the parent
    if (model->node_count == 1)
    {
        if (model->nodes[0].is_skinned)
        {
            Entity_AddSkinnedMeshRenderer(parent);
            SkinnedMeshRendererComponent* r = Entity_GetSkinnedMeshRenderer(parent);
            r->mesh = model->nodes[0].skinned_mesh;
            r->material = model->nodes[0].material;
            r->root_animator_entity_id = parent.id;
        }
        else
        {
            Entity_AddMeshRenderer(parent);
            MeshRendererComponent* r = Entity_GetMeshRenderer(parent);
            r->mesh = model->nodes[0].mesh;
            r->material = model->nodes[0].material;
        }

        return;
    }


    // For multi mesh models, spawn an entity for each mesh
    for (uint32_t i = 0; i < model->node_count; i++)
    {
        // Create the entity
        char child_name[MAX_NAME_LENGTH];
        
        if (model->nodes[i].is_skinned)
        {
            if (!model->nodes[i].skinned_mesh)
                continue;

            snprintf(child_name, MAX_NAME_LENGTH, "%s", model->nodes[i].skinned_mesh->name);
        }
        else
        {
            if (!model->nodes[i].mesh)
                continue;

            snprintf(child_name, MAX_NAME_LENGTH, "%s", model->nodes[i].mesh->name);
        }

        Entity child = Entity_Create(parent.scene, child_name);

        // Set it up in the hierarchy
        Entity_SetParent(child, parent);

        // Make it's transform default
        Transform* child_t = Entity_GetTransform(child);
        Transform_SetLocalPosition(child_t, (Vector3){0, 0, 0});
        Transform_SetLocalRotation(child_t, (Quaternion){0, 0, 0, 1});
        Transform_SetLocalScale(child_t, (Vector3){1, 1, 1});

        // Give it the specific mesh and material
        if (model->nodes[i].is_skinned)
        {
            Entity_AddSkinnedMeshRenderer(child);
            SkinnedMeshRendererComponent* r = Entity_GetSkinnedMeshRenderer(child);
            r->mesh = model->nodes[i].skinned_mesh;
            r->material = model->nodes[i].material;
            r->root_animator_entity_id = parent.id;
        }
        else
        {
            Entity_AddMeshRenderer(child);
            MeshRendererComponent* r = Entity_GetMeshRenderer(child);
            r->mesh = model->nodes[i].mesh;
            r->material = model->nodes[i].material;
        }

        // Handle bone attachments
        if (model->animation_count > 0 && model->skeleton && model->skeleton->bone_count > 0)
        {
            int bone_idx = -1;

            for (int b = 0; b < model->skeleton->bone_count; b++)
            {
                if (strcmp(model->skeleton->bones[b].name, child_name) == 0)
                {
                    bone_idx = b;
                    break;
                }
            }

            if (bone_idx != -1)
            {
                Entity_AddBoneAttachment(child);
                BoneAttachmentComponent* ba = Entity_GetBoneAttachment(child);
                ba->target_bone_index = bone_idx;
                ba->local_offset = Matrix4Identity();
            }
        }
    }
}





// Recursive function to walk the Left-Child/Right-Sibling tree
static void GatherDescendants(Scene* scene, uint32_t current_id, uint32_t* out_array, uint32_t max_count, uint32_t* current_count, bool recursive)
{
    if (current_id == ENTITY_NONE || *current_count >= max_count)
        return;

    // Start at the first child
    uint32_t child_id = scene->transforms[current_id].first_child_id;
    
    // Loop through all siblings
    while (child_id != ENTITY_NONE)
    {
        if (*current_count < max_count) 
        {
            out_array[*current_count] = child_id;
            (*current_count)++;

            // If recursive, dive into this child's children before moving to the next sibling
            if (recursive)
                GatherDescendants(scene, child_id, out_array, max_count, current_count, recursive);
        }

        child_id = scene->transforms[child_id].next_sibling_id;
    }
}





// Fills an array with child entity IDs. Returns the number of children found.
uint32_t Entity_GetChildren(Entity entity, uint32_t* out_array, uint32_t max_count, bool recursive)
{
    if (!Entity_IsValid(entity) || !out_array)
        return 0;
    
    uint32_t count = 0;
    GatherDescendants(entity.scene, entity.id, out_array, max_count, &count, recursive);

    return count;
}





// Walks up the tree hierarchy to find the first parent that has a specific component
Entity Entity_GetParentWithComponent(Entity entity, uint32_t component_mask)
{
    if (!Entity_IsValid(entity))
        return (Entity){ ENTITY_NONE, NULL };

    uint32_t current_parent = entity.scene->transforms[entity.id].parent_id;

    while (current_parent != ENTITY_NONE)
    {
        // Check if this parent has the component we want
        if ((entity.scene->component_masks[current_parent] & component_mask) == component_mask)
            return (Entity){ current_parent, entity.scene };
        
        // Move up to the next parent
        current_parent = entity.scene->transforms[current_parent].parent_id;
    }

    return (Entity){ ENTITY_NONE, NULL }; // Not found
}





// Recursively searches an entities hierarchy to find an entity with a specific name
static uint32_t SearchHierarchyForName(Scene* scene, uint32_t current_id, const char* target_name)
{
    // Check if the current entity matches the name
    if (scene->component_masks[current_id] & COMPONENT_NAME)
    {
        if (strcmp(scene->names[current_id].name, target_name) == 0)
            return current_id;
    }

    // Iterate through all children
    uint32_t child = scene->transforms[current_id].first_child_id;
    
    while (child != ENTITY_NONE)
    {
        uint32_t found_id = SearchHierarchyForName(scene, child, target_name);
        if (found_id != ENTITY_NONE)
            return found_id; 

        child = scene->transforms[child].next_sibling_id;
    }

    return ENTITY_NONE;
}





// Searches through an entities children to find one with a matching name
Entity Entity_FindChildByName(Entity entity, const char* name)
{
    if (!Entity_IsValid(entity) || !name)
        return (Entity){ENTITY_NONE, NULL};

    uint32_t found_id = SearchHierarchyForName(entity.scene, entity.id, name);

    if (found_id != ENTITY_NONE)
        return (Entity){found_id, entity.scene};

    return (Entity){ENTITY_NONE, NULL};
}





// Finds a specific bone index in an animator component
int Entity_GetAnimatorBoneIndex(Entity entity, const char* bone_name)
{
    if (!Entity_IsValid(entity)) 
        return -1;
    
    // Check if it actually has an animator
    if (!(entity.scene->component_masks[entity.id] & COMPONENT_ANIMATOR)) 
        return -1;
    
    AnimatorComponent* anim = &entity.scene->animators[entity.id];
    if (!anim->skeleton) 
        return -1;

    // Search the skeleton for the bone name
    for (uint32_t i = 0; i < anim->skeleton->bone_count; i++) 
    {
        if (strcmp(anim->skeleton->bones[i].name, bone_name) == 0) {
            return i;
        }
    }

    return -1; // Bone not found
}





// Remove physics properties from an entity
void Entity_RemovePhysics(Entity entity)
{
    if (!Entity_IsValid(entity)) return;

    // Check if the entity actually has physics attached
    if (entity.scene->component_masks[entity.id] & COMPONENT_COLLIDER)
    {
        ColliderComponent* c = &entity.scene->colliders[entity.id];
        
        if (c->physics_handle)
        {
            // Pass it to the bridge to permanently delete the C++ memory
            Physics_DestroyBody(entity.scene->physics_world, c->physics_handle);
            c->physics_handle = NULL;
        }
        
        // Strip the flags off the entity so the engine stops trying to sync it
        entity.scene->component_masks[entity.id] &= ~COMPONENT_COLLIDER;
        entity.scene->component_masks[entity.id] &= ~COMPONENT_RIGIDBODY;
    }
}





// Remove an entities rigidbody
void Entity_RemoveRigidbody(Entity entity)
{
    if (!Entity_IsValid(entity)) return;
    
    if (entity.scene->component_masks[entity.id] & COMPONENT_RIGIDBODY)
    {
        ColliderComponent* c = &entity.scene->colliders[entity.id];
        
        // Makes bullet turn it into a static mesh
        Physics_AddRigidbody(entity.scene->physics_world, c->physics_handle, 0.0f);
        
        // Remove the Rigidbody bit, but keep the Collider bit
        entity.scene->component_masks[entity.id] &= ~COMPONENT_RIGIDBODY;
    }
}










// Sets the single layer of an entity (clears other layers)
void Entity_SetLayer(Entity entity, uint8_t layer_index)
{
    if (!Entity_IsValid(entity) || layer_index >= 32)
        return;

    entity.scene->layer_masks[entity.id] = (1u << layer_index);
}





// Gets the first active layer index of an entity (0-31)
uint8_t Entity_GetLayer(Entity entity)
{
    if (!Entity_IsValid(entity))
        return 0;

    uint32_t mask = entity.scene->layer_masks[entity.id];
    for (uint8_t i = 0; i < 32; i++)
    {
        if (mask & (1u << i))
            return i;
    }

    return 0;
}





// Sets the full layer bitmask of an entity (supports multiple layers)
void Entity_SetLayerMask(Entity entity, uint32_t mask)
{
    if (!Entity_IsValid(entity))
        return;

    entity.scene->layer_masks[entity.id] = mask;
}





// Gets the full layer bitmask of an entity
uint32_t Entity_GetLayerMask(Entity entity)
{
    if (!Entity_IsValid(entity))
        return 0;

    return entity.scene->layer_masks[entity.id];
}





// Adds a layer to an entity's mask
void Entity_AddLayer(Entity entity, uint8_t layer_index)
{
    if (!Entity_IsValid(entity) || layer_index >= 32)
        return;

    entity.scene->layer_masks[entity.id] |= (1u << layer_index);
}






// Removes a layer from an entity's mask
void Entity_RemoveLayer(Entity entity, uint8_t layer_index)
{
    if (!Entity_IsValid(entity) || layer_index >= 32)
        return;

    entity.scene->layer_masks[entity.id] &= ~(1u << layer_index);
}






// Checks if an entity belongs to a specific layer
bool Entity_HasLayer(Entity entity, uint8_t layer_index)
{
    if (!Entity_IsValid(entity) || layer_index >= 32)
        return false;

    return (entity.scene->layer_masks[entity.id] & (1u << layer_index)) != 0;
}





// Sets a single layer for an entity and all its descendants
void Entity_SetLayerRecursively(Entity entity, uint8_t layer_index)
{
    if (!Entity_IsValid(entity) || layer_index >= 32)
        return;

    Entity_SetLayer(entity, layer_index);

    uint32_t child_buffer[MAX_ENTITIES];
    uint32_t child_count = Entity_GetChildren(entity, child_buffer, MAX_ENTITIES, true);

    for (uint32_t i = 0; i < child_count; i++)
    {
        Entity_SetLayer((Entity){child_buffer[i], entity.scene}, layer_index);
    }
}





// Sets a layer bitmask for an entity and all its descendants
void Entity_SetLayerMaskRecursively(Entity entity, uint32_t mask)
{
    if (!Entity_IsValid(entity))
        return;

    Entity_SetLayerMask(entity, mask);

    uint32_t child_buffer[MAX_ENTITIES];
    uint32_t child_count = Entity_GetChildren(entity, child_buffer, MAX_ENTITIES, true);
    
    for (uint32_t i = 0; i < child_count; i++)
    {
        Entity_SetLayerMask((Entity){child_buffer[i], entity.scene}, mask);
    }
}










// Remove a specified component from an entity
void Entity_RemoveComponent(Entity entity, ComponentMask component)
{
    if (!Entity_IsValid(entity))
        return;

    // Call respective functions depending on whether a rigidbody or collider is removed
    if (component & COMPONENT_COLLIDER)
    {
        Entity_RemovePhysics(entity); 
        
        component &= ~COMPONENT_COLLIDER;
        component &= ~COMPONENT_RIGIDBODY; 
    }
    else if (component & COMPONENT_RIGIDBODY)
    {
        Entity_RemoveRigidbody(entity);
        
        component &= ~COMPONENT_RIGIDBODY;
    }


    // Cleanup dynamic memory for an animator component
    if (component & COMPONENT_ANIMATOR)
    {
        AnimatorComponent* anim = &entity.scene->animators[entity.id];

        if (anim->final_bone_matrices != NULL)
        {
            free(anim->final_bone_matrices);
            anim->final_bone_matrices = NULL;
        }
    }

    if ((component & COMPONENT_TEXT_RENDERER) && (entity.scene->component_masks[entity.id] & COMPONENT_TEXT_RENDERER))
        TextRenderer_ReleaseResources(entity);

    if (component & COMPONENT_UI_RECT_TRANSFORM)
        component |= COMPONENT_UI_CANVAS | COMPONENT_UI_IMAGE | COMPONENT_UI_TEXT | COMPONENT_UI_BUTTON;

    Scene* scene = entity.scene;
    const ComponentMask ui_components = COMPONENT_UI_CANVAS | COMPONENT_UI_RECT_TRANSFORM | COMPONENT_UI_IMAGE | COMPONENT_UI_TEXT | COMPONENT_UI_BUTTON;
    if (component & ui_components)
    {
        if (scene->ui_state.hovered_entity_id == entity.id)
            scene->ui_state.hovered_entity_id = ENTITY_NONE;
        if (scene->ui_state.pressed_entity_id == entity.id)
            scene->ui_state.pressed_entity_id = ENTITY_NONE;

        scene->ui_state.blocks_pointer = false;
        scene->ui_state.layout_dirty = true;
    }
    

    // The bitwise operation:
    // If the mask is 1111 (Has everything) and we want to remove 0010 (Transform):
    // ~0010 becomes 1101. 
    // 1111 AND 1101 = 1101 (Transform is now removed)
    entity.scene->component_masks[entity.id] &= ~component;
}



// Removes a custom script
void Entity_UnbindScript(Entity entity, void* target_instance_data)
{
    if (!Entity_IsValid(entity)) return;
    
    // Check if the entity has any scripts
    if (!(entity.scene->component_masks[entity.id] & COMPONENT_SCRIPT)) return;

    ScriptComponent* script_comp = &entity.scene->scripts[entity.id];

    // Search for the specific script we want to remove
    for (uint32_t i = 0; i < script_comp->count; i++)
    {
        if (script_comp->instances[i].instance_data == target_instance_data)
        {
            // If the script has an "OnDestroy function", call it
            if (script_comp->instances[i].OnDestroy != NULL)
            {
                // 1. The user provided custom cleanup! Run it!
                script_comp->instances[i].OnDestroy(entity, target_instance_data);
            }
            else
            {
                // No OnDestroy function provided, free the script memory
                free(target_instance_data); 
            }

            // Overwrite this slot with the data from the LAST slot in the array
            script_comp->instances[i] = script_comp->instances[script_comp->count - 1];
            
            // Shrink the array size
            script_comp->count--;

            // If that was the very last script, turn off the script mask entirely
            if (script_comp->count == 0)
                entity.scene->component_masks[entity.id] &= ~COMPONENT_SCRIPT;

            return;
        }
    }
}















// Sets the name of an entity
void Entity_SetName(Entity entity, const char* name)
{
    if (!Entity_IsValid(entity) || !name)
        return;

    // Copy the string into the ECS array
    snprintf(entity.scene->names[entity.id].name, MAX_NAME_LENGTH, "%s", name);

    // Tell ECS this entity has a name
    entity.scene->component_masks[entity.id] |= COMPONENT_NAME;
}





// Sets the tag of an entity
void Entity_SetTag(Entity entity, const char* tag)
{
    if (!Entity_IsValid(entity))
        return;

    entity.scene->component_masks[entity.id] |= COMPONENT_TAG;

    // Copy string
    snprintf(entity.scene->tags[entity.id].tag, MAX_NAME_LENGTH, "%s", tag);
}





// Adds a transform to an entity with a specified position, rotation, and scale
void Entity_AddTransform(Entity entity)
{
    if (!Entity_IsValid(entity))
        return;

    Transform* t = &entity.scene->transforms[entity.id];
    t->entity = entity;
    t->local_position = (Vector3){0, 0, 0};
    t->local_rotation = QuaternionIdentity();
    t->local_scale = (Vector3){1, 1, 1};

    t->local_rotation_euler = (Vector3){0.0f, 0.0f, 0.0f};

    t->world_matrix = Matrix4Identity();

    // Set entity to child of the scene
    t->parent_id = ENTITY_NONE;
    t->first_child_id = ENTITY_NONE;
    t->next_sibling_id = ENTITY_NONE;
    t->prev_sibling_id = ENTITY_NONE;

    t->is_dirty = true;

    // Register the component
    entity.scene->component_masks[entity.id] |= COMPONENT_TRANSFORM;
}





// Adds a mesh renderer component to an entity with a specified mesh and material
void Entity_AddMeshRenderer(Entity entity)
{
    if (!Entity_IsValid(entity)) return;

    MeshRendererComponent* r = &entity.scene->mesh_renderers[entity.id];
    r->entity = entity;
    r->is_active = true;
    r->mesh = NULL;
    r->material = NULL;
    r->casts_shadows = true;
    r->receives_shadows = true;

    entity.scene->component_masks[entity.id] |= COMPONENT_MESH_RENDERER;
}





// Adds a skinned mesh renderer component to an entity with a specified skinned mesh and material
void Entity_AddSkinnedMeshRenderer(Entity entity)
{
    if (!Entity_IsValid(entity)) return;

    SkinnedMeshRendererComponent* r = &entity.scene->skinned_mesh_renderers[entity.id];
    r->entity = entity;
    r->is_active = true;
    r->mesh = NULL;
    r->material = NULL;
    r->casts_shadows = true;
    r->receives_shadows = true;
    r->pose_bounds = (AABB){ {0, 0, 0}, {0, 0, 0} };
    r->root_animator_entity_id = 0;

    entity.scene->component_masks[entity.id] |= COMPONENT_SKINNED_MESH_RENDERER;
}





// Adds a camera component to an entity with a specified FOX, near clipping plane, and far clipping plane
void Entity_AddCamera(Entity entity)
{
    if (!Entity_IsValid(entity)) return;

    CameraComponent* cam = &entity.scene->cameras[entity.id];
    cam->entity = entity;
    cam->is_active = true;
    cam->fov = 80;
    cam->nearZ = 0.1f;
    cam->farZ = 1000.0f;
    cam->culling_masks = 0xFFFFFFFF;
    cam->render_order = 0;
    cam->clear_flags = CLEAR_COLOR | CLEAR_DEPTH;
    cam->viewport_rect_x = 0.0f;
    cam->viewport_rect_y = 0.0f;
    cam->viewport_rect_width = 1.0f;
    cam->viewport_rect_height = 1.0f;
    cam->viewport_x = 0;
    cam->viewport_y = 0;
    cam->viewport_width = 0;
    cam->viewport_height = 0;

    entity.scene->component_masks[entity.id] |= COMPONENT_CAMERA;
}





// Adds a point light component to an entity with specified light attributes
void Entity_AddLight(Entity entity)
{
    if (!Entity_IsValid(entity)) return;
    
    LightComponent* light = &entity.scene->lights[entity.id];
    light->entity = entity;
    light->is_active = true;
    light->type = LIGHT_POINT;
    light->color = (Color){1, 1, 1, 1};
    light->intensity = 1.0f;
    light->ambient_strength = 0.0f;
    light->constant = 1.0f;
    light->linear = 0.09f;
    light->quadratic = 0.032f;
    light->inner_cut_off = 12.5f;
    light->outer_cut_off = 17.5f;
    light->shadow_box_size = 0.0f;
    light->shadow_cascade_count = SHADOW_CASCADE_COUNT_DEFAULT;
    light->shadow_max_distance = 100.0f;
    light->cascade_split_lambda = 0.5f;
    light->cascade_blend_fraction = 0.12f;
    light->casts_shadows = true;
    
    entity.scene->component_masks[entity.id] |= COMPONENT_LIGHT;
}





// Adds a box collider to an entity
void Entity_AddColliderBox(Entity entity)
{
    if (!Entity_IsValid(entity)) return;

    ColliderComponent* c = &entity.scene->colliders[entity.id];
    c->owner = entity;
    c->is_active = true;
    c->type = COLLIDER_BOX;
    c->is_trigger = false;
    c->mesh_ptr = NULL;
    c->extents = (Vector3){0.5f, 0.5f, 0.5f};
    c->radius = 0.0f;
    c->touching_count = 0;
    Transform* t = &entity.scene->transforms[entity.id];
    c->mesh_scale = (Vector3){1.0f, 1.0f, 1.0f};

    // Creates a static box for the physics engine
    c->physics_handle = Physics_CreateBoxCollider(entity.scene->physics_world, entity.id, t->local_position, c->extents, c->is_trigger);
    Physics_SetBodyScale(c->physics_handle, t->local_scale);
    Physics_SetBodyRotation(c->physics_handle, t->local_rotation);

    // Push default layers/mask to the physics
    c->collision_layer = COLLISION_LAYER_DEFAULT;
    c->collision_mask = COLLISION_MASK_ALL;
    Physics_SetCollisionFilter(entity.scene->physics_world, c->physics_handle, c->collision_layer, c->collision_mask);

    entity.scene->component_masks[entity.id] |= COMPONENT_COLLIDER;
}





// Adds a box collider while automatically finding mesh extends
void Entity_AddColliderBoxAuto(Entity entity)
{
    if (!Entity_IsValid(entity)) return;

    // Ensure the entity actually has a mesh to read
    if (!(entity.scene->component_masks[entity.id] & COMPONENT_MESH_RENDERER))
    {
        Log_Warning("WARNING: Cannot Auto-Fit Box Collider. Entity has no Mesh.");
        return;
    }

    MeshRendererComponent* r = &entity.scene->mesh_renderers[entity.id];

    if (r->mesh)
    {
        AABB bounds = r->mesh->local_bounds;

        // Calculate the extents (full size) from the local bounds
        Vector3 extents = {
            (bounds.max.x - bounds.min.x),
            (bounds.max.y - bounds.min.y),
            (bounds.max.z - bounds.min.z)
        };

        Entity_AddColliderBox(entity);
        ColliderComponent* c = &entity.scene->colliders[entity.id];
        c->extents = extents;
        if (c->physics_handle)
            Physics_SetBoxExtents(c->physics_handle, extents);
    }
}





// Adds a sphere collider to an entity
void Entity_AddColliderSphere(Entity entity)
{
    if (!Entity_IsValid(entity)) return;

    ColliderComponent* c = &entity.scene->colliders[entity.id];
    c->owner = entity;
    c->is_active = true;
    c->type = COLLIDER_SPHERE;
    c->is_trigger = false;
    c->mesh_ptr = NULL;
    c->extents = (Vector3){0, 0, 0};
    c->radius = 0.5f;
    c->touching_count = 0;
    Transform* t = &entity.scene->transforms[entity.id];
    c->mesh_scale = (Vector3){1.0f, 1.0f, 1.0f};

    // Creates a static sphere
    c->physics_handle = Physics_CreateSphereCollider(entity.scene->physics_world, entity.id, t->local_position, c->radius, c->is_trigger);
    Physics_SetBodyScale(c->physics_handle, t->local_scale);
    Physics_SetBodyRotation(c->physics_handle, t->local_rotation);

    // Push default layers/mask to Bullet
    c->collision_layer = COLLISION_LAYER_DEFAULT;
    c->collision_mask = COLLISION_MASK_ALL;
    Physics_SetCollisionFilter(entity.scene->physics_world, c->physics_handle, c->collision_layer, c->collision_mask);

    entity.scene->component_masks[entity.id] |= COMPONENT_COLLIDER;
}





// Adds a collider to an entity that matches its mesh
void Entity_AddColliderMesh(Entity entity)
{
    if (!Entity_IsValid(entity))
        return;
    
    ColliderComponent* c = &entity.scene->colliders[entity.id];
    c->owner = entity;
    c->is_active = true;
    c->type = COLLIDER_MESH;
    c->is_trigger = false;
    c->is_convex = false;
    c->mesh_ptr = NULL;
    c->extents = (Vector3){0, 0, 0};
    c->radius = 0.0f;
    c->touching_count = 0;

    Transform* t = &entity.scene->transforms[entity.id];
    c->mesh_scale = t->local_scale;

    // Cannot build physics mesh without a valud mesh_ptr
    c->physics_handle = NULL;

    // Push default layers/mask to Bullet
    c->collision_layer = COLLISION_LAYER_DEFAULT;
    c->collision_mask = COLLISION_MASK_ALL;

    entity.scene->component_masks[entity.id] |= COMPONENT_COLLIDER;
}





// Adds a rigidbody to an entity with a specified mass
void Entity_AddRigidbody(Entity entity)
{
    if (!Entity_IsValid(entity)) return;

    // If the entity doesn't have a collider, return
    if (!(entity.scene->component_masks[entity.id] & COMPONENT_COLLIDER))
    {
        Log_Warning("WARNING: Entity must have a Collider BEFORE adding a Rigidbody\n");
        return;
    }

    ColliderComponent* c = &entity.scene->colliders[entity.id];
    
    // Don't let users make Complex Meshes (not convex) dynamic
    if (c->type == COLLIDER_MESH && !c->is_convex)
    {
        Log_Warning("WARNING: Non-convex Mesh Colliders cannot be Rigidbodies. Ignoring.\n");
        return;
    }

    RigidbodyComponent* rb = &entity.scene->rigidbodies[entity.id];
    rb->owner = entity;
    rb->is_active = true;
    rb->mass = 1.0f;
    rb->linear_drag = 0.0f;
    rb->angular_drag = 0.05f; // A bit of rotational drag looks more realistic
    rb->use_gravity = true;
    rb->is_kinematic = false;
    rb->freeze_rot_x = false;
    rb->freeze_rot_y = false;
    rb->freeze_rot_z = false;

    // Change the static collider into a dynamic physics object
    Physics_AddRigidbody(entity.scene->physics_world, c->physics_handle, 1.0f);
    Physics_SetDamping(c->physics_handle, rb->linear_drag, rb->angular_drag);
    Physics_SetGravityState(entity.scene->physics_world, c->physics_handle, rb->use_gravity);
    Physics_SetRotationConstraints(c->physics_handle, rb->freeze_rot_x, rb->freeze_rot_y, rb->freeze_rot_z);

    entity.scene->component_masks[entity.id] |= COMPONENT_RIGIDBODY;
}





// Adds an audio listener to an entity
void Entity_AddAudioListener(Entity entity)
{
    if (!Entity_IsValid(entity)) return;
    
    AudioListenerComponent* listener = &entity.scene->audio_listeners[entity.id];
    listener->entity = entity;
    listener->is_active = true;

    entity.scene->component_masks[entity.id] |= COMPONENT_AUDIO_LISTENER;
}





// Adds an audio source to an entity
void Entity_AddAudioSource(Entity entity)
{
    if (!Entity_IsValid(entity)) return;
    
    AudioSourceComponent* src = &entity.scene->audio_sources[entity.id];
    src->entity = entity;
    src->is_active = true;
    src->clip = (AudioClipHandle){0};
    src->volume = 1.0f;
    src->pitch = 1.0f;
    src->loop = false;
    src->play_on_awake = false;
    src->is_playing = false;
    src->is_spatial = true;
    src->min_distance = 1.0f;
    src->max_distance = 50.0f;

    entity.scene->component_masks[entity.id] |= COMPONENT_AUDIO_SOURCE;
}





// Addds an animator to an entity
void Entity_AddAnimator(Entity entity)
{
    if (!Entity_IsValid(entity))
        return;

    uint32_t id = entity.id;
    entity.scene->component_masks[id] |= COMPONENT_ANIMATOR;

    AnimatorComponent* anim = &entity.scene->animators[id];
    
    // Core setup
    anim->is_active = true;
    anim->entity = entity; 
    anim->skeleton = NULL;
    anim->current_clip = NULL;

    // Playback defaults
    anim->current_time_ticks = 0.0f;
    anim->is_playing = true;
    anim->playback_speed = 1.0f;

    // Allocate the memory if it doesn't already exist
    if (anim->final_bone_matrices == NULL)
        anim->final_bone_matrices = malloc(sizeof(Matrix4) * MAX_BONES);

    // Initialize all matrices to Identity
    for (int i = 0; i < MAX_BONES; i++)
        anim->final_bone_matrices[i] = Matrix4Identity();
}





// Adds a bone attachment to an entity
void Entity_AddBoneAttachment(Entity entity)
{
    if (!Entity_IsValid(entity))
        return;

    uint32_t id = entity.id;
    entity.scene->component_masks[id] |= COMPONENT_BONE_ATTACHMENT;

    BoneAttachmentComponent* attachment = &entity.scene->bone_attachments[id];

    attachment->owner = entity;
    attachment->is_active = true;
    attachment->target_bone_index = 0;
    attachment->local_offset = Matrix4Identity();
}





// Adds a line renderer to an entity
void Entity_AddLineRenderer(Entity entity)
{
    if (!Entity_IsValid(entity))
        return;

    uint32_t id = entity.id;
    entity.scene->component_masks[id] |= COMPONENT_LINE_RENDERER;

    LineRendererComponent* line = &entity.scene->line_renderers[id];

    line->entity = entity;
    line->is_active = true;
    line->point_count = 0;
    line->start_thickness = 0.3;
    line->end_thickness = 0.3;
    line->color = (Color){0.8f, 0.8f, 0.8f, 1.0f};
    line->is_loop = false;
    line->use_world_space = true;

    line->dynamic_mesh = Asset_CreateDynamicMesh(entity.scene->asset_manager, MAX_LINE_POINTS * 2, MAX_LINE_POINTS * 6);
    line->material = NULL;

    if (!line->dynamic_mesh)
        Log_Error("ERROR: Line renderer on entity %u has no mesh and will not draw.", id);
}





// Adds a sprite renderer to a component
void Entity_AddSpriteRenderer(Entity entity)
{
    if (!Entity_IsValid(entity))
        return;

    uint32_t id = entity.id;
    entity.scene->component_masks[id] |= COMPONENT_SPRITE_RENDERER;

    SpriteRendererComponent* sprite = &entity.scene->sprite_renderers[id];
    sprite->entity = entity;
    sprite->is_active = true;
    sprite->color = (Color){1.0f, 1.0f, 1.0f, 1.0f};
    sprite->material = NULL;
    sprite->quad = Asset_GetBuiltinQuad(entity.scene->asset_manager);

    if (!sprite->quad)
        Log_Error("ERROR: Sprite renderer on entity %u has no quad and will not draw.", id);
}





// Adds a 3D text renderer to an entity
void Entity_AddTextRenderer(Entity entity)
{
    if (!Entity_IsValid(entity))
        return;

    uint32_t id = entity.id;
    entity.scene->component_masks[id] |= COMPONENT_TEXT_RENDERER;

    TextRendererComponent* text = &entity.scene->text_renderers[entity.id];
    text->entity = entity;
    text->is_active = true;
    TextScope_Init(&text->scope);
    text->size_scale = 1.0f;
    text->horizontal_align = TEXT_ALIGN_H_CENTER;
    text->vertical_align = TEXT_ALIGN_V_CENTER;
    text->is_lit = false;
    text->layout_hash = 0;
    
    // Re-adding keeps the existing GPU mesh and material instead of leaking them
    if (!text->dynamic_mesh)
        text->dynamic_mesh = Asset_CreateDynamicMesh(entity.scene->asset_manager, MAX_TEXT_LENGTH * 4, MAX_TEXT_LENGTH * 6);

    if (!text->dynamic_mesh)
        Log_Error("ERROR: Text renderer on entity %u has no mesh and will not draw.", entity.id);
}





// Adds a local reflection/irradiance probe volume.
void Entity_AddReflectionProbe(Entity entity)
{
    if (!Entity_IsValid(entity))
        return;

    ReflectionProbeComponent* probe = &entity.scene->reflection_probes[entity.id];
    probe->entity = entity;
    probe->is_active = true;
    probe->box_extents = (Vector3){1.0f, 1.0f, 1.0f};
    probe->blend_distance = 1.0f;
    probe->priority = 0;
    probe->capture_resolution = 128;
    probe->revision = 1;
    probe->dirty = true;
    probe->captured = false;

    entity.scene->component_masks[entity.id] |= COMPONENT_REFLECTION_PROBE;
}





// Initializes a default rect transform
static void Entity_InitDefaultRectTransform(Entity entity, bool stretch)
{
    RectTransformComponent* rect = &entity.scene->ui_rect_transforms[entity.id];
    rect->entity = entity;
    
    if (stretch)
    {
        rect->anchor_min = (Vector2){0.0f, 0.0f};
        rect->anchor_max = (Vector2){1.0f, 1.0f};
        rect->size_delta = (Vector2){0.0f, 0.0f};
    }
    else
    {
        rect->anchor_min = (Vector2){0.5f, 0.5f};
        rect->anchor_max = (Vector2){0.5f, 0.5f};
        rect->size_delta = (Vector2){100.0f, 100.0f};
    }

    rect->pivot = (Vector2){0.5f, 0.5f};
    rect->anchored_position = (Vector2){0.0f, 0.0f};
    rect->screen_x = 0.0f;
    rect->screen_y = 0.0f;
    rect->screen_width = 0.0f;
    rect->screen_height = 0.0f;
    rect->is_dirty = true;
    
    entity.scene->component_masks[entity.id] |= COMPONENT_UI_RECT_TRANSFORM;
    entity.scene->ui_state.layout_dirty = true;
}





// Adds a Rect Transform
void Entity_AddRectTransform(Entity entity)
{
    if (!Entity_IsValid(entity))
        return;
    if (entity.scene->component_masks[entity.id] & COMPONENT_UI_RECT_TRANSFORM)
        return;

    Entity_InitDefaultRectTransform(entity, false);
}





// Adds a UI Canvas component
void Entity_AddUICanvas(Entity entity)
{
    if (!Entity_IsValid(entity))
        return;

    if (!(entity.scene->component_masks[entity.id] & COMPONENT_UI_RECT_TRANSFORM))
        Entity_InitDefaultRectTransform(entity, true);

    UICanvasComponent* canvas = &entity.scene->ui_canvases[entity.id];
    canvas->entity = entity;
    canvas->is_active = true;
    canvas->sort_order = 0;
    canvas->scale_mode = UI_CANVAS_SCALE_WITH_SCREEN_SIZE;
    canvas->reference_resolution = (Vector2){1920.0f, 1080.0f};
    canvas->match_width_or_height = 0.5f;
    canvas->blocks_raycasts = true;
    canvas->scale_factor = 1.0f;

    entity.scene->component_masks[entity.id] |= COMPONENT_UI_CANVAS;
    RectTransform_MarkDirty(entity);
}





// Adds a UI image component
void Entity_AddUIImage(Entity entity)
{
    if (!Entity_IsValid(entity))
        return;

    if (!(entity.scene->component_masks[entity.id] & COMPONENT_UI_RECT_TRANSFORM))
        Entity_InitDefaultRectTransform(entity, false);

    UIImageComponent* image = &entity.scene->ui_images[entity.id];
    image->entity = entity;
    image->is_active = true;
    image->texture = NULL;
    image->color = (Color){1.0f, 1.0f, 1.0f, 1.0f};
    image->raycast_target = true;

    entity.scene->component_masks[entity.id] |= COMPONENT_UI_IMAGE;
}





// Adds a UI text component
void Entity_AddUIText(Entity entity)
{
    if (!Entity_IsValid(entity))
        return;

    if (!(entity.scene->component_masks[entity.id] & COMPONENT_UI_RECT_TRANSFORM))
        Entity_InitDefaultRectTransform(entity, false);

    UITextComponent* ui_text = &entity.scene->ui_texts[entity.id];
    ui_text->entity = entity;
    ui_text->is_active = true;
    ui_text->text[0] = '\0';
    ui_text->font = NULL;
    ui_text->color = (Color){1.0f, 1.0f, 1.0f, 1.0f};
    ui_text->alignment = UI_TEXT_ALIGN_LEFT;
    ui_text->font_size = 32.0f;
    ui_text->wrap = false;
    ui_text->raycast_target = false;

    entity.scene->component_masks[entity.id] |= COMPONENT_UI_TEXT;
}





// Adds a UI button component
void Entity_AddUIButton(Entity entity)
{
    if (!Entity_IsValid(entity))
        return;

    if (!(entity.scene->component_masks[entity.id] & COMPONENT_UI_RECT_TRANSFORM))
        Entity_InitDefaultRectTransform(entity, false);

    UIButtonComponent* button = &entity.scene->ui_buttons[entity.id];
    button->entity = entity;
    button->is_active = true;
    button->interactable = true;
    button->current_state = UI_BUTTON_STATE_NORMAL;
    button->color_normal = (Color){1.0f, 1.0f, 1.0f, 1.0f};
    button->color_hovered = (Color){0.85f, 0.85f, 0.85f, 1.0f};
    button->color_pressed = (Color){0.7f, 0.7f, 0.7f, 1.0f};
    button->color_disabled = (Color){0.5f, 0.5f, 0.5f, 0.5f};
    button->clicked_this_frame = false;

    entity.scene->component_masks[entity.id] |= COMPONENT_UI_BUTTON;
}





// Adds a custom script to an entity
void Entity_BindScript(Entity entity, ScriptInstance new_script)
{
    if (!Entity_IsValid(entity)) return;
    
    ScriptComponent* script_comp = &entity.scene->scripts[entity.id];
    
    // Check if the number of custom script has been maxed out
    if (script_comp->count >= MAX_SCRIPTS_PER_ENTITY)
    {
        Log_Error("ERROR: Entity %d exceeded maximum scripts limit of (%d)\n", entity.id, MAX_SCRIPTS_PER_ENTITY);
        return;
    }
    
    // Get the next available slot
    uint32_t index = script_comp->count;

    // Slot the new script in
    script_comp->instances[index] = new_script;
    script_comp->instances[index].entity = entity;
    script_comp->instances[index].is_active = true;              // Scripts start active by default
    script_comp->instances[index].is_enabled_internal = false;   // Engine hasn't formally "enabled" it yet
    script_comp->instances[index].has_started = false;
    
    // Increment the counter
    script_comp->count++;
    
    // Tell the ECS this entity has at least one script
    entity.scene->component_masks[entity.id] |= COMPONENT_SCRIPT;
}





// Sets a scripts active state
void Script_SetActive(Entity entity, void* instance_data, bool active)
{
    if (!Entity_IsValid(entity)) return;

    if (!(entity.scene->component_masks[entity.id] & COMPONENT_SCRIPT)) return;

    ScriptComponent* script_comp = &entity.scene->scripts[entity.id];
    
    // Find the specific instance
    for (uint32_t s = 0; s < script_comp->count; s++)
    {
        if (script_comp->instances[s].instance_data == instance_data)
        {
            script_comp->instances[s].is_active = active;
            return;
        }
    }
}





// Returns whether a specific script instance is active or not
bool Script_IsActive(Entity entity, void* instance_data)
{
    if (!Entity_IsValid(entity)) return false;

    if (!(entity.scene->component_masks[entity.id] & COMPONENT_SCRIPT)) return false;

    ScriptComponent* script_comp = &entity.scene->scripts[entity.id];
    
    // Find the specific instance
    for (uint32_t s = 0; s < script_comp->count; s++)
    {
        if (script_comp->instances[s].instance_data == instance_data)
        {
            return script_comp->instances[s].is_active;
        }
    }

    return false;
}















// Returns the name of an entity
const char* Entity_GetName(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;

    return entity.scene->names[entity.id].name;
}





// Returns the tag of an entity
const char* Entity_GetTag(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;

    if (entity.scene->component_masks[entity.id] & COMPONENT_TAG)
        return entity.scene->tags[entity.id].tag;
    
    return NULL;
}





// Returns an entities transform struct
Transform* Entity_GetTransform(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;
    
    // Ensure the entity actually has a transform before returning a pointer to it
    if ((entity.scene->component_masks[entity.id] & COMPONENT_TRANSFORM) == COMPONENT_TRANSFORM)
    {
        return &entity.scene->transforms[entity.id];
    }
    
    return NULL;
}





// Returns an entities Renderable struct
MeshRendererComponent* Entity_GetMeshRenderer(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;

    if ((entity.scene->component_masks[entity.id] & COMPONENT_MESH_RENDERER) == COMPONENT_MESH_RENDERER)
        return &entity.scene->mesh_renderers[entity.id];
    
    return NULL;
}





// Returns an entities Renderable struct
SkinnedMeshRendererComponent* Entity_GetSkinnedMeshRenderer(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;

    if ((entity.scene->component_masks[entity.id] & COMPONENT_SKINNED_MESH_RENDERER) == COMPONENT_SKINNED_MESH_RENDERER)
        return &entity.scene->skinned_mesh_renderers[entity.id];
    
    return NULL;
}





// Returns an entities Mesh Handle
Mesh* Entity_GetMesh(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;
    
    // Check if the entity actually has a render component
    if (entity.scene->component_masks[entity.id] & COMPONENT_MESH_RENDERER)
        return entity.scene->mesh_renderers[entity.id].mesh;
    
    return NULL;
}





// Returns an entities SkinnedMesh
SkinnedMesh* Entity_GetSkinnedMesh(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;
    
    // Check if the entity actually has a skinned render component
    if (entity.scene->component_masks[entity.id] & COMPONENT_SKINNED_MESH_RENDERER)
        return entity.scene->skinned_mesh_renderers[entity.id].mesh;
    
    return NULL;
}





// Returns an entities camera struct
CameraComponent* Entity_GetCamera(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;

    if ((entity.scene->component_masks[entity.id] & COMPONENT_CAMERA) == COMPONENT_CAMERA)
        return &entity.scene->cameras[entity.id];

    return NULL;
}





// Returns an entities point light struct
LightComponent* Entity_GetLight(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;

    if ((entity.scene->component_masks[entity.id] & COMPONENT_LIGHT) == COMPONENT_LIGHT)
        return &entity.scene->lights[entity.id];

    return NULL;
}





// Returns an entities collider struct (Regardless of type)
ColliderComponent* Entity_GetCollider(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;
    
    if (!(entity.scene->component_masks[entity.id] & COMPONENT_COLLIDER))
        return NULL;
    
    return &entity.scene->colliders[entity.id];
}





// Returns an entities Rigibody struct
RigidbodyComponent* Entity_GetRigidbody(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;
    
    if (!(entity.scene->component_masks[entity.id] & COMPONENT_RIGIDBODY))
        return NULL;
    
    return &entity.scene->rigidbodies[entity.id];
}





// Returns an entities audio listener
AudioListenerComponent* Entity_GetAudioListener(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;

    if ((entity.scene->component_masks[entity.id] & COMPONENT_AUDIO_LISTENER) == COMPONENT_AUDIO_LISTENER)
        return &entity.scene->audio_listeners[entity.id];

    return NULL;
}





// Returns an entities audio source
AudioSourceComponent* Entity_GetAudioSource(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;

    if ((entity.scene->component_masks[entity.id] & COMPONENT_AUDIO_SOURCE) == COMPONENT_AUDIO_SOURCE)
        return &entity.scene->audio_sources[entity.id];

    return NULL;
}





// Returns an entities animator component
AnimatorComponent* Entity_GetAnimator(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;
    
    if ((entity.scene->component_masks[entity.id] & COMPONENT_ANIMATOR) == COMPONENT_ANIMATOR)
        return &entity.scene->animators[entity.id];
    
    return NULL;
}





// Returns an entities bone attachment
BoneAttachmentComponent* Entity_GetBoneAttachment(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;

    if ((entity.scene->component_masks[entity.id] & COMPONENT_BONE_ATTACHMENT) == COMPONENT_BONE_ATTACHMENT)
        return &entity.scene->bone_attachments[entity.id];

    return NULL;
}





// Returns an entities line renderer
LineRendererComponent* Entity_GetLineRenderer(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;

    if ((entity.scene->component_masks[entity.id] & COMPONENT_LINE_RENDERER) == COMPONENT_LINE_RENDERER)
        return &entity.scene->line_renderers[entity.id];

    return NULL;
}





// Returns an entities sprite renderer
SpriteRendererComponent* Entity_GetSpriteRenderer(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;

    if ((entity.scene->component_masks[entity.id] & COMPONENT_SPRITE_RENDERER) == COMPONENT_SPRITE_RENDERER)
        return &entity.scene->sprite_renderers[entity.id];

    return NULL;
}





// Returns an entities text renderer
TextRendererComponent* Entity_GetTextRenderer(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;

    if ((entity.scene->component_masks[entity.id] & COMPONENT_TEXT_RENDERER) == COMPONENT_TEXT_RENDERER)
        return &entity.scene->text_renderers[entity.id];
    
    return NULL;
}





// Returns an entity's local reflection probe.
ReflectionProbeComponent* Entity_GetReflectionProbe(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;

    if ((entity.scene->component_masks[entity.id] & COMPONENT_REFLECTION_PROBE) == COMPONENT_REFLECTION_PROBE)
        return &entity.scene->reflection_probes[entity.id];

    return NULL;
}





// Returns an entities UI canvas
UICanvasComponent* Entity_GetUICanvas(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;
    
    if ((entity.scene->component_masks[entity.id] & COMPONENT_UI_CANVAS) == COMPONENT_UI_CANVAS)
        return &entity.scene->ui_canvases[entity.id];
    
    return NULL;
}





// Returns an entities Rect Transform
RectTransformComponent* Entity_GetRectTransform(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;
    
    if ((entity.scene->component_masks[entity.id] & COMPONENT_UI_RECT_TRANSFORM) == COMPONENT_UI_RECT_TRANSFORM)
        return &entity.scene->ui_rect_transforms[entity.id];
    
    return NULL;
}





// Returns an entities UI image
UIImageComponent* Entity_GetUIImage(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;
    
    if ((entity.scene->component_masks[entity.id] & COMPONENT_UI_IMAGE) == COMPONENT_UI_IMAGE)
        return &entity.scene->ui_images[entity.id];
    
    return NULL;
}





// Returns an entities UI Text
UITextComponent* Entity_GetUIText(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;
    
    if ((entity.scene->component_masks[entity.id] & COMPONENT_UI_TEXT) == COMPONENT_UI_TEXT)
        return &entity.scene->ui_texts[entity.id];
    
    return NULL;
}





// Returns an entities UI Button
UIButtonComponent* Entity_GetUIButton(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;
    
    if ((entity.scene->component_masks[entity.id] & COMPONENT_UI_BUTTON) == COMPONENT_UI_BUTTON)
        return &entity.scene->ui_buttons[entity.id];
    
    return NULL;
}





// Returns the pointer to all the entities scripts
ScriptComponent* Entity_GetScripts(Entity entity)
{
    if (!Entity_IsValid(entity))
        return NULL;
    
    // Check if the entity actually has any scripts
    if (!(entity.scene->component_masks[entity.id] & COMPONENT_SCRIPT))
        return NULL;

    return &entity.scene->scripts[entity.id];
}