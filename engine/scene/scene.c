#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include "scene.h"
#include "scene/physics_bridge.h"



// Creates a scene and returns a pointer
Scene* Scene_Create()
{
    // Allocate the struct on the Heap
    Scene* scene = (Scene*)malloc(sizeof(Scene));
    
    if (scene)
        Scene_Init(scene);
    else
        Log_Error("ERROR: Failed to allocate memory for Scene");
    
    return scene;
}





// Destroys a scene, removes everything
void Scene_Destroy(Scene* scene)
{
    if (!scene) return;

    // Shutdown physics, free any internal allocations
    Scene_ShutdownPhysics(scene);
    RetainedUI_Shutdown(scene);
    
    // Free the struct
    free(scene);
}





// Initializes empty scene with default global light and physics
void Scene_Init(Scene* scene)
{
    if (!scene) return;


    // Mark all slots as empty
    memset(scene, COMPONENT_NONE, sizeof(Scene));

    scene->main_camera_id = 0;

    scene->physics_world = Physics_InitWorld();
    scene->gravity = (Vector3){0.0f, -9.81f, 0.0f};

    // Setting environment map information
    scene->has_env_map = false;
    scene->env_map = NULL;
    scene->background_color = (Color){0.8f, 0.8f, 0.8f, 1.0f};

    // Set ambience variables
    scene->ambient_color = (Color){1.0f, 1.0f, 1.0f, 1.0f};
    scene->ambient_illumination = 0.15f;
    scene->exposure = 1.0f;
}





// Clears a scene
void Scene_Clear(Scene* scene)
{
    if (!scene)
        return;

    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        Entity e = { i, scene };

        // Dismantle physics components
        if (scene->component_masks[i] & COMPONENT_COLLIDER)
            Entity_RemovePhysics(e); 

        // Disabled entities are skipped, but their text GPU resources still have to go
        if (scene->component_masks[i] & COMPONENT_TEXT_RENDERER)
            TextRenderer_ReleaseResources(e);

        if (scene->component_masks[i] == COMPONENT_NONE)
            continue;

        // Free any custom script memory
        if (scene->component_masks[i] & COMPONENT_SCRIPT)
        {
            ScriptComponent* sc = &scene->scripts[i];

            for (uint32_t s = 0; s < sc->count; s++)
            {
                if (sc->instances[s].has_started && sc->instances[s].OnDestroy)
                {
                    sc->instances[s].OnDestroy(e, sc->instances[s].instance_data);
                }
            }

            sc->count = 0;
        }

        // Remove all ECS data
        scene->component_masks[i] = 0;
        scene->is_active_self[i] = false;
        scene->is_active_in_hierarchy[i] = false;
        
        // Reset all entity names    
        scene->names[i].name[0] = '\0';
    }

    RetainedUI_Reset(scene);
}





// Gets the position data from a Matrix4
static inline Vector3 Matrix4GetPosition(Matrix4 m)
{
    return (Vector3){ m.m03, m.m13, m.m23 };
}





// Simple array search
static bool ArrayContains(uint32_t* array, uint32_t count, uint32_t value)
{
    for (uint32_t i = 0; i < count; i++)
    {
        if (array[i] == value) return true;
    }

    return false;
}





// Dispatches collision events to any scripts
static void DispatchCollisionEvent(Scene* scene, uint32_t entity_id, uint32_t other_id, CollisionEventType event_type)
{
    // If this entity has no scripts, do nothing
    if (!(scene->component_masks[entity_id] & COMPONENT_SCRIPT)) return;
    
    ScriptComponent* sc = &scene->scripts[entity_id];
    ColliderComponent* c1 = &scene->colliders[entity_id];
    ColliderComponent* c2 = &scene->colliders[other_id];
    
    // If at least one collider is a trigger, it is a Trigger Event. Otherwise, it's a Collision Event.
    bool is_trigger = (c1->is_trigger || c2->is_trigger);
    
    Entity self = { entity_id, scene };
    Entity other = { other_id, scene };
    
    for (uint32_t s = 0; s < sc->count; s++)
    {
        ScriptInstance* script = &sc->instances[s];
        
        if (is_trigger) 
        {
            if (event_type == EVENT_ENTER && script->OnTriggerEnter) script->OnTriggerEnter(self, other, script->instance_data);
            if (event_type == EVENT_STAY  && script->OnTriggerStay)  script->OnTriggerStay(self, other, script->instance_data);
            if (event_type == EVENT_EXIT  && script->OnTriggerExit)  script->OnTriggerExit(self, other, script->instance_data);
        } 
        else 
        {
            if (event_type == EVENT_ENTER && script->OnCollisionEnter) script->OnCollisionEnter(self, other, script->instance_data);
            if (event_type == EVENT_STAY  && script->OnCollisionStay)  script->OnCollisionStay(self, other, script->instance_data);
            if (event_type == EVENT_EXIT  && script->OnCollisionExit)  script->OnCollisionExit(self, other, script->instance_data);
        }
    }
}





// Helper to find a specific bone's timeline in a clip
static AnimationChannel* FindChannel(AnimationClip* clip, const char* bone_name)
{
    for (uint32_t i = 0; i < clip->channel_count; i++)
    {
        if (strcmp(clip->channels[i].bone_name, bone_name) == 0)
            return &clip->channels[i];
    }

    return NULL;
}





// Helper to find the bone's ID in the flat skeleton array
static int FindBoneIndex(Skeleton* skel, const char* name)
{
    for (uint32_t i = 0; i < skel->bone_count; i++)
    {
        if (strcmp(skel->bones[i].name, name) == 0)
            return i;
    }

    return -1;
}





// Interpolates positions in an animation
static Vector3 InterpolatePosition(AnimationChannel* channel, float anim_time)
{
    // If only 1 frame, return it
    if (channel->position_count == 1)
        return channel->positions[0].value;

    // Clamp to the first frame
    if (anim_time <= channel->positions[0].time) 
        return channel->positions[0].value;

    // Clamp to the last frame
    if (anim_time >= channel->positions[channel->position_count - 1].time)
        return channel->positions[channel->position_count - 1].value;

    // Find the current frame index
    uint32_t p0_index = 0;
    for (uint32_t i = 0; i < channel->position_count - 1; i++)
    {
        if (anim_time < channel->positions[i + 1].time)
        {
            p0_index = i;
            break;
        }
    }

    uint32_t p1_index = p0_index + 1;

    // Calculate the interpolation factor (t)
    float delta_time = channel->positions[p1_index].time - channel->positions[p0_index].time;
    float factor = (anim_time - channel->positions[p0_index].time) / delta_time;

    return Vector3Lerp(channel->positions[p0_index].value, channel->positions[p1_index].value, factor);
}





// Interpolates Rotations in an animation
static Quaternion InterpolateRotation(AnimationChannel* channel, float anim_time)
{
    // If only 1 frame, return it
    if (channel->rotation_count == 1)
        return channel->rotations[0].value;

    // Clamp to the first frame
    if (anim_time <= channel->rotations[0].time) 
        return channel->rotations[0].value;

    // Clamp to the last frame
    if (anim_time >= channel->rotations[channel->rotation_count - 1].time)
        return channel->rotations[channel->rotation_count - 1].value;

    // Find the current frame index
    uint32_t p0_index = 0;
    for (uint32_t i = 0; i < channel->rotation_count - 1; i++)
    {
        if (anim_time < channel->rotations[i + 1].time)
        {
            p0_index = i;
            break;
        }
    }

    uint32_t p1_index = p0_index + 1;

    float delta_time = channel->rotations[p1_index].time - channel->rotations[p0_index].time;
    float factor = (anim_time - channel->rotations[p0_index].time) / delta_time;

    return QuaternionSlerp(channel->rotations[p0_index].value, channel->rotations[p1_index].value, factor);
}





// Interpolates Scales in an animation
static Vector3 InterpolateScale(AnimationChannel* channel, float anim_time)
{
    // If only 1 frame, return it
    if (channel->scale_count == 1)
        return channel->scales[0].value;

    // Clamp to the first frame
    if (anim_time <= channel->scales[0].time) 
        return channel->scales[0].value;

    // Clamp to the last frame
    if (anim_time >= channel->scales[channel->scale_count - 1].time)
        return channel->scales[channel->scale_count - 1].value;

    // Find the current frame index
    uint32_t p0_index = 0;
    for (uint32_t i = 0; i < channel->scale_count - 1; i++)
    {
        if (anim_time < channel->scales[i + 1].time)
        {
            p0_index = i;
            break;
        }
    }

    uint32_t p1_index = p0_index + 1;

    float delta_time = channel->scales[p1_index].time - channel->scales[p0_index].time;
    float factor = (anim_time - channel->scales[p0_index].time) / delta_time;

    return Vector3Lerp(channel->scales[p0_index].value, channel->scales[p1_index].value, factor);
}





// Recursively Cascades through bone transform in a skeleton tree
static void CalculateBoneTransform(SkeletonNode* node, Matrix4 parent_transform, AnimatorComponent* anim)
{
    Matrix4 local_transform = node->default_local_transform;

    // If this bone is animated, calculate its local matrix for this exact microsecond
    AnimationChannel* channel = FindChannel(anim->current_clip, node->name);
    if (channel) 
    {
        Vector3 anim_pos = InterpolatePosition(channel, anim->current_time_ticks);
        Quaternion anim_rot = InterpolateRotation(channel, anim->current_time_ticks);
        Vector3 anim_scale = InterpolateScale(channel, anim->current_time_ticks);
        
        local_transform = Matrix4CreateTransform(anim_pos, anim_rot, anim_scale);
    }

    // Multiply Local by Parent to get the Global space
    Matrix4 global_transform = Matrix4Multiply(parent_transform, local_transform);

    // If this node is an actual Bone that affects vertices, save it for the GPU
    int bone_index = FindBoneIndex(anim->skeleton, node->name);
    if (bone_index != -1) 
    {
        // Global Transform * Inverse Bind Matrix
        anim->final_bone_matrices[bone_index] = Matrix4Multiply(global_transform, anim->skeleton->bones[bone_index].inverse_bind);
    }

    // Recurse down to all children
    for (uint32_t i = 0; i < node->child_count; i++)
    {
        CalculateBoneTransform(&node->children[i], global_transform, anim);
    }
}





// Updates the scene
// Runs custom scripts (OnUpdate) and audio sources/listeners
void Scene_Update(Scene* scene)
{
    if (!scene)
        return;

    // Execute any custom scripts
    Scene_UpdateScripts(scene);

    // Update animation timelines
    Scene_UpdateAnimators(scene);
    
    // Cache pose bounds for skinned meshes
    Scene_UpdateSkinnedMeshBounds(scene);

    // Update all transforms in the scene
    Scene_UpdateTransforms(scene);

    // Update all bone attachments
    Scene_UpdateBoneAttachments(scene);

    // Update all line renderers
    Scene_UpdateLineRenderers(scene, NULL);

    // Rebuild any text renderers whose layout changed
    Scene_UpdateTextRenderers(scene);

    // Update all audio components
    Scene_UpdateAudio(scene);
}





// Runs physics and other fixed time operations
void Scene_FixedUpdate(Scene* scene)
{
    if (!scene)
        return;

    // Execute Fixed Updates in scripts
    Scene_FixedUpdateScripts(scene);

    // update transforms incase scripts moved objects
    Scene_UpdateTransforms(scene);


    // Run the physics engine for the time frame
    Scene_SyncPhysicsPreSim(scene);
    Scene_StepPhysicsAndCollisions(scene);
    Scene_SyncPhysicsPostSim(scene);

    
    // Update transforms again based on physics results
    Scene_UpdateTransforms(scene);
}





// Runs the OnUpdate function for all scripts in a scene
void Scene_UpdateScripts(Scene* scene)
{
    if (!scene)
        return;

    // Execute any custom scripts
    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (!scene->is_active_in_hierarchy[i]) continue;

        if (scene->component_masks[i] & COMPONENT_SCRIPT)
        {
            ScriptComponent* script_comp = &scene->scripts[i];
            Entity e = { i, scene };

            // Loop through every script attached to this entity
            for (uint32_t s = 0; s < script_comp->count; s++)
            {
                ScriptInstance* script = &script_comp->instances[s];

                // Catch state changes first
                if (script->is_active && !script->is_enabled_internal)
                {
                    if (script->OnEnable != NULL)
                        script->OnEnable(e, script->instance_data);
                    
                    script->is_enabled_internal = true;
                }
                else if (!script->is_active && script->is_enabled_internal)
                {
                    if (script->OnDisable != NULL)
                        script->OnDisable(e, script->instance_data);
                    
                    script->is_enabled_internal = false;
                }

                // Skip script if it's disabled
                if (!script->is_active)
                    continue;

                // Run OnStart once
                if (!script->has_started)
                {
                    if (script->OnStart != NULL)
                        script->OnStart(e, script->instance_data);

                    script->has_started = true;
                }

                // Run OnUpdate every frame
                if (script->OnUpdate != NULL)
                    script->OnUpdate(e, script->instance_data);
            }
        }
    }
}





// Runs the OnFixedUpdate function for all scripts in a scene
void Scene_FixedUpdateScripts(Scene* scene)
{
    if (!scene)
        return;

    // Execute Fixed Updates in scripts
    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (!scene->is_active_in_hierarchy[i]) continue;

        if (scene->component_masks[i] & COMPONENT_SCRIPT)
        {
            ScriptComponent* script_comp = &scene->scripts[i];
            Entity e = { i, scene };

            for (uint32_t s = 0; s < script_comp->count; s++)
            {
                ScriptInstance* script = &script_comp->instances[s];

                // Catch state changes first
                if (script->is_active && !script->is_enabled_internal)
                {
                    if (script->OnEnable != NULL)
                        script->OnEnable(e, script->instance_data);
                    
                    script->is_enabled_internal = true;
                }
                else if (!script->is_active && script->is_enabled_internal)
                {
                    if (script->OnDisable != NULL)
                        script->OnDisable(e, script->instance_data);
                    
                    script->is_enabled_internal = false;
                }

                // Skip script if it's disabled
                if (!script->is_active)
                    continue;
                
                // Ensure OnStart has run before FixedUpdate
                if (!script->has_started)
                {
                    if (script->OnStart != NULL)
                        script->OnStart(e, script->instance_data);
                    
                    script->has_started = true;
                }

                if (script->OnFixedUpdate != NULL)
                    script->OnFixedUpdate(e, script->instance_data);
            }
        }
    }
}





// Updates and synchronizes all audio components
void Scene_UpdateAudio(Scene* scene)
{
    if (!scene)
        return;

    // Update the main audio listener
    uint32_t listener_mask = COMPONENT_TRANSFORM | COMPONENT_AUDIO_LISTENER;

    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (!scene->is_active_in_hierarchy[i]) continue;

        if ((scene->component_masks[i] & listener_mask) == listener_mask)
        {
            Transform* t = &scene->transforms[i];
            
            // Sync the listener to this entity's transform
            Vector3 pos = Transform_GetGlobalPosition(t);
            Vector3 forward = Transform_GetForwardVector(t);
            Vector3 up = Transform_GetUpVector(t);
            
            Audio_SetListenerPosition(pos, forward, up);
            break; // Only 1 listener per scene, so we break
        }
    }


    // Update all audio sources
    uint32_t source_mask = COMPONENT_TRANSFORM | COMPONENT_AUDIO_SOURCE;
    
    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (!scene->is_active_in_hierarchy[i]) continue;

        if ((scene->component_masks[i] & source_mask) == source_mask)
        {
            Transform* t = &scene->transforms[i];
            AudioSourceComponent* src = &scene->audio_sources[i];

            // Setup spatial parameters
            Audio_SetSpatial(src->clip, src->is_spatial);
            if (src->is_spatial)
            {
                Vector3 pos = Transform_GetGlobalPosition(t);
                Audio_SetSourcePosition(src->clip, pos);
                Audio_SetSourceDistances(src->clip, src->min_distance, src->max_distance);
            }

            if (src->is_playing)
            {
                if (!Audio_IsPlaying(src->clip))
                    Audio_Play(src->clip, src->volume, src->loop);
            }
            else
            {
                if (Audio_IsPlaying(src->clip))
                    Audio_Stop(src->clip);
            }
        }
    }
}





// Runs every frame to recalculate the 3D ribbon for all line renderers
void Scene_UpdateLineRenderers(Scene* scene, const Vector3* view_position)
{
    if (!scene)
        return;

    // Get the camera position
    Vector3 cam_pos;
    if (view_position)
    {
        cam_pos = *view_position;
    }
    else
    {
        uint32_t cam_id = scene->main_camera_id;
        if (cam_id >= MAX_ENTITIES)
            return;
        
        cam_pos = Matrix4GetPosition(scene->transforms[cam_id].world_matrix);
    }

    // Loop through any line renderers in the scene and update the lines mesh
    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (!scene->is_active_in_hierarchy[i])
            continue;

        if (!(scene->component_masks[i] & COMPONENT_LINE_RENDERER))
            continue;

        LineRendererComponent* line = &scene->line_renderers[i];
        
        // A line needs at least 2 points
        if (line->point_count < 2)
            continue;
        
        // Allocate temporary CPU memory for the new geometry
        uint32_t virtual_count = line->is_loop ? line->point_count + 1 : line->point_count;
        uint32_t vertex_count = virtual_count * 2;
        uint32_t index_count = (virtual_count - 1) * 6; // 2 triangles per segment

        Vertex3D* temp_verts = calloc(vertex_count, sizeof(Vertex3D));
        uint32_t* temp_indices = calloc(index_count, sizeof(uint32_t));

        Vector3* processed_points = malloc(virtual_count * sizeof(Vector3));
        Transform* t = &scene->transforms[i];


        // --- Space conversion ---
        for (uint32_t p = 0; p < line->point_count; p++)
        {
            if (line->use_world_space)
                processed_points[p] = line->points[p];
            else
                processed_points[p] = Matrix4MultiplyVector3(t->world_matrix, line->points[p]);
        }

        if (line->is_loop)
            processed_points[line->point_count] = processed_points[0];

        
            // --- Generate Vertices ---
        for (uint32_t p = 0; p < virtual_count; p++)
        {
            Vector3 current = processed_points[p];
            Vector3 next;
            Vector3 prev;

            // Get the next point
            if (p < virtual_count - 1)
                next = processed_points[p + 1];
            else if (line->is_loop)
                next = processed_points[1];
            else
                next = Vector3Add(current, Vector3Subtract(current, processed_points[p - 1]));

            // Get the previous point
            if (p > 0)
                prev = processed_points[p - 1];
            else if (line->is_loop)
                prev = processed_points[virtual_count - 2]; // The last actual point
            else
                prev = Vector3Subtract(current, Vector3Subtract(processed_points[1], current));
        
            // Calculate the miter tangent (average of incoming and outgoing)
            Vector3 dir_in = Vector3Normalize(Vector3Subtract(current, prev));
            Vector3 dir_out = Vector3Normalize(Vector3Subtract(next, current));
            Vector3 tangent = Vector3Normalize(Vector3Add(dir_in, dir_out));

            if (tangent.x == 0.0f && tangent.y == 0.0f && tangent.z == 0.0f)
                tangent = dir_out;

            
            // Calculate the camera direction specific to this exact vertex
            Vector3 cam_dir = Vector3Normalize(Vector3Subtract(cam_pos, current));
            
            // Safety fallback to prevent NaN if the camera is exactly inside the line
            if (cam_dir.x == 0.0f && cam_dir.y == 0.0f && cam_dir.z == 0.0f)
                cam_dir = (Vector3){0.0f, 1.0f, 0.0f};

            Vector3 right = Vector3Normalize(Vector3Cross(cam_dir, tangent));

            // Because the corner is angled, the ribbon must expand slightly outward to maintain exact visual thickness
            float dot_miter = (dir_out.x * tangent.x) + (dir_out.y * tangent.y) + (dir_out.z * tangent.z); 
            float miter_factor = (dot_miter > 0.1f) ? (1.0f / dot_miter) : 1.0f;
            if (miter_factor > 5.0f)
                miter_factor = 5.0f; // Clamp to prevent exploding spikes on extreme corners

            float percent = (virtual_count > 1) ? (float)p / (float)(virtual_count - 1) : 0.0f;
            float current_thickness = line->start_thickness + (line->end_thickness - line->start_thickness) * percent;
            
            // Multiply by miter_factor to push the corner outward appropriately
            Vector3 offset = Vector3Scale(right, current_thickness * 0.5f * miter_factor);

            // Top Vertex
            temp_verts[p*2].position = Vector3Add(current, offset);
            temp_verts[p*2].normal = cam_dir; // Pointing at the camera so physics lighting illuminates it
            temp_verts[p*2].tangent = tangent;
            temp_verts[p*2].uv = (Vector2){ percent, 1.0f };

            // Bottom Vertex
            temp_verts[p*2 + 1].position = Vector3Subtract(current, offset);
            temp_verts[p*2 + 1].normal = cam_dir;
            temp_verts[p*2 + 1].tangent = tangent;
            temp_verts[p*2 + 1].uv = (Vector2){ percent, 0.0f };
        }

        // --- Generate Indices ---
        uint32_t idx = 0;
        for (uint32_t p = 0; p < virtual_count - 1; p++)
        {
            // Triangle 1 (Top-Left, Bottom-Left, Top-Right)
            temp_indices[idx++] = p * 2;
            temp_indices[idx++] = p * 2 + 1;
            temp_indices[idx++] = (p + 1) * 2;

            // Triangle 2 (Bottom-Left, Bottom-Right, Top-Right)
            temp_indices[idx++] = p * 2 + 1;
            temp_indices[idx++] = (p + 1) * 2 + 1;
            temp_indices[idx++] = (p + 1) * 2;
        }

        // --- Send to GPU ---
        Asset_UpdateDynamicMesh(scene->asset_manager, line->dynamic_mesh, temp_verts, vertex_count, temp_indices, index_count);

        free(processed_points);
        free(temp_verts);
        free(temp_indices);
    }
}





// Folds raw bytes into an FNV-1a hash
static uint32_t HashBytes(uint32_t hash, const void* data, size_t size)
{
    const uint8_t* bytes = (const uint8_t*)data;
    
    for (size_t i = 0; i < size; i++)
    {
        hash ^= bytes[i];
        hash *= 16777619u;
    }

    return hash;
}





// Hashes every input that affects a text renderer's glyph mesh
static uint32_t TextRenderer_LayoutHash(const TextRendererComponent* text)
{
    uint32_t hash = HashBytes(2166136261u, text->scope.text, strlen(text->scope.text));

    hash = HashBytes(hash, &text->scope.font, sizeof(text->scope.font));
    hash = HashBytes(hash, &text->scope.font_size, sizeof(text->scope.font_size));
    hash = HashBytes(hash, &text->horizontal_align, sizeof(text->horizontal_align));
    hash = HashBytes(hash, &text->vertical_align, sizeof(text->vertical_align));
    
    return hash;
}





// Keeps text renderer materials in sync with their font and rebuilds glyph meshes only when the layout changed
void Scene_UpdateTextRenderers(Scene* scene)
{
    if (!scene)
        return;

    AssetManager* am = scene->asset_manager;
    
    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (!scene->is_active_in_hierarchy[i])
            continue;

        if (!(scene->component_masks[i] & COMPONENT_TEXT_RENDERER))
            continue;
        
        TextRendererComponent* text = &scene->text_renderers[i];
        if (!text->dynamic_mesh)
            continue;
        
        // Scripts can write the text buffer directly, so never trust it to be terminated
        text->scope.text[MAX_TEXT_LENGTH - 1] = '\0';
        
        Font* font = text->scope.font;
        if (font && font->texture_atlas)
        {
            if (!text->material)
            {
                text->material = Asset_CreateMaterial(am, "TextRendererMat", font->texture_atlas, NULL);
            }
            else if (text->material->albedo_texture != font->texture_atlas)
            {
                text->material->albedo_texture = font->texture_atlas;
                Asset_SyncMaterialGPU(am, text->material);
            }
        }

        uint32_t hash = TextRenderer_LayoutHash(text);
        if (hash == text->layout_hash)
            continue;
        
        text->layout_hash = hash;
        
        Vertex3D vertices[MAX_TEXT_LENGTH * 4];
        uint32_t indices[MAX_TEXT_LENGTH * 6];
        uint32_t glyph_count = Font_BuildTextMesh(&text->scope, text->horizontal_align, text->vertical_align, TEXT_RENDERER_UNITS_PER_PIXEL, vertices, indices, MAX_TEXT_LENGTH);

        // An empty update leaves the GPU buffers untouched, so the zero index count is what hides the old glyphs
        Asset_UpdateDynamicMesh(am, text->dynamic_mesh, vertices, glyph_count * 4, indices, glyph_count * 6);
        if (glyph_count > 0)
            text->dynamic_mesh->local_bounds = Mesh_CalculateAABB(vertices, glyph_count * 4);
    }
}





// Helper function to trigger enable/disable events
static void TriggerScriptStateChange(Scene* scene, uint32_t entity_id, bool is_enabling)
{
    if (!(scene->component_masks[entity_id] & COMPONENT_SCRIPT)) return;

    ScriptComponent* script_comp = &scene->scripts[entity_id];
    Entity e = { entity_id, scene };

    for (uint32_t s = 0; s < script_comp->count; s++)
    {
        ScriptInstance* script = &script_comp->instances[s];
        
        if (is_enabling && script->OnEnable != NULL)
            script->OnEnable(e, script->instance_data);
        else if (!is_enabling && script->OnDisable != NULL)
            script->OnDisable(e, script->instance_data);
    }
}





// Helper function to update the scene tree
static void UpdateTransformTree(Scene* scene, uint32_t entity_id, Matrix4* parent_world, bool force_update)
{
    if (entity_id == ENTITY_NONE) return;

    Transform* t = &scene->transforms[entity_id];

    // Hierarchy cascade for enabling and disabling
    bool was_active = scene->is_active_in_hierarchy[entity_id];
    
    bool parent_is_active = (t->parent_id != ENTITY_NONE) ? scene->is_active_in_hierarchy[t->parent_id] : true;
    
    bool now_active = scene->is_active_self[entity_id] && parent_is_active;
    scene->is_active_in_hierarchy[entity_id] = now_active;

    if (was_active != now_active)
    {
        TriggerScriptStateChange(scene, entity_id, now_active);
        force_update = true;
    }
    

    // If entity or parent moved, recalculate
    bool needs_update = t->is_dirty || force_update;

    if (needs_update)
    {
        Matrix4 local = Matrix4CreateTransform(t->local_position, t->local_rotation, t->local_scale);

        // Build the World Matrix
        if (parent_world != NULL)
            t->world_matrix = Matrix4Multiply(*parent_world, local);
        else
            t->world_matrix = local;

        // transform is clean for this frame
        t->is_dirty = false;
    }


    // --- Left Child, Right Sibling Traversal ---
    // Process the oldest child. Pass the parents world_matrix to them
    if (t->first_child_id != ENTITY_NONE)
        UpdateTransformTree(scene, t->first_child_id, &t->world_matrix, needs_update);

    // Process our next sibling. Siblings share the same parent, 
    if (t->next_sibling_id != ENTITY_NONE)
        UpdateTransformTree(scene, t->next_sibling_id, parent_world, force_update);
}





// Updates all animators in a scene
void Scene_UpdateAnimators(Scene* scene)
{
    if (!scene)
        return;

    uint32_t required_mask = COMPONENT_TRANSFORM | COMPONENT_ANIMATOR;
    float delta_time = Time_DeltaTime();

    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (!scene->is_active_in_hierarchy[i])
            continue;

        if ((scene->component_masks[i] & required_mask) != required_mask)
            continue;

        AnimatorComponent* anim = &scene->animators[i];
        if (!anim->is_active || !anim->is_playing || !anim->current_clip) continue;

        // Advance timeline
        float ticks_per_sec = anim->current_clip->ticks_per_second;
        anim->current_time_ticks += (delta_time * ticks_per_sec * anim->playback_speed);
        
        // Loop timeline
        if (anim->current_time_ticks >= anim->current_clip->duration_ticks)
            anim->current_time_ticks = fmodf(anim->current_time_ticks, anim->current_clip->duration_ticks);
        
        // Update any skeletal animations
        if (anim->skeleton && anim->skeleton->bone_count > 0)
            CalculateBoneTransform(anim->skeleton->root_node, Matrix4Identity(), anim);
    }
}





// Resolved bone matrices of a skinned mesh
static Matrix4* ResolveSkinnedMeshBones(Scene* scene, uint32_t renderer_entity_id, SkinnedMeshRendererComponent* rc)
{
    uint32_t anim_id = rc->root_animator_entity_id;

    if (anim_id != 0 && anim_id != ENTITY_NONE)
    {
        if (scene->component_masks[anim_id] & COMPONENT_ANIMATOR)
            return scene->animators[anim_id].final_bone_matrices;
    }
    else if (scene->component_masks[renderer_entity_id] & COMPONENT_ANIMATOR)
    {
        return scene->animators[renderer_entity_id].final_bone_matrices;
    }

    return NULL;
}





// Update the AABB bounds of skinned meshes
void Scene_UpdateSkinnedMeshBounds(Scene* scene)
{
    if (!scene)
        return;

    uint32_t required_mask = COMPONENT_SKINNED_MESH_RENDERER;

    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (!scene->is_active_in_hierarchy[i])
            continue;

        if ((scene->component_masks[i] & required_mask) != required_mask)
            continue;

        SkinnedMeshRendererComponent* rc = &scene->skinned_mesh_renderers[i];
        if (!rc->is_active || !rc->mesh)
            continue;

        Matrix4* bone_ptr = ResolveSkinnedMeshBones(scene, i, rc);
        if (bone_ptr != NULL)
            rc->pose_bounds = SkinnedMesh_ComputePoseAABB(rc->mesh, bone_ptr);
        else
            rc->pose_bounds = rc->mesh->local_bounds;
    }
}





// Updates all bone attachments in a scene
void Scene_UpdateBoneAttachments(Scene* scene)
{
    if (!scene)
        return;

    uint32_t required_mask = COMPONENT_TRANSFORM | COMPONENT_BONE_ATTACHMENT;

    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (!scene->is_active_in_hierarchy[i])
            continue;

        if ((scene->component_masks[i] & required_mask) != required_mask)
            continue;

        BoneAttachmentComponent* attachment = &scene->bone_attachments[i];
        if (!attachment->is_active)
            continue;

        Transform* t = &scene->transforms[i];

        uint32_t parent_id = t->parent_id;
        if (parent_id == ENTITY_NONE || parent_id >= MAX_ENTITIES)
            continue;
        
        if (!(scene->component_masks[parent_id] & COMPONENT_ANIMATOR))
            continue;

        // Get the Animator and Skeleton
        AnimatorComponent* parent_anim = &scene->animators[parent_id];
        Skeleton* skel = parent_anim->skeleton;

        if (!skel || !parent_anim->final_bone_matrices)
            continue;
        if (attachment->target_bone_index < 0 || (uint32_t)attachment->target_bone_index >= skel->bone_count || (uint32_t)attachment->target_bone_index >= MAX_BONES)
            continue;
        
        // Fetch the bone matrix
        Matrix4 gpu_bone_mat = parent_anim->final_bone_matrices[attachment->target_bone_index];        
        Matrix4 bind_matrix = Matrix4Inverse(skel->bones[attachment->target_bone_index].inverse_bind);
        Matrix4 pure_world_bone = Matrix4Multiply(gpu_bone_mat, bind_matrix);

        Transform* parent_t = &scene->transforms[t->parent_id];
        Matrix4 scaled_bone = Matrix4Multiply(parent_t->world_matrix, pure_world_bone);

        // Apply the user's custom rotation/position offset
        Matrix4 final_matrix = Matrix4Multiply(scaled_bone, attachment->local_offset);
        
        // We set the LOCAL values, and treat it as a root entity (no parent).
        t->local_position = (Vector3){ final_matrix.m03, final_matrix.m13, final_matrix.m23 };
        t->local_rotation = QuaternionFromMatrix(final_matrix);
        
        // Mark as dirty so the Physics System knows to fix the colliders
        t->is_dirty = true;
        
        // Overwrite the world matrix immediately for rendering
        t->world_matrix = final_matrix;

        // If this attached entity has children, cascade the new matrix
        if (t->first_child_id != ENTITY_NONE)
            UpdateTransformTree(scene, t->first_child_id, &t->world_matrix, true);
    }
}





// Updates all transforms in a scene graph
void Scene_UpdateTransforms(Scene* scene)
{
    if (!scene) return;

    uint32_t mask = COMPONENT_TRANSFORM;

    // Find all the Root entities and build their trees downwards
    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if ((scene->component_masks[i] & mask) == mask)
        {
            if (scene->transforms[i].parent_id == ENTITY_NONE)
            {
                // Start recursion
                UpdateTransformTree(scene, i, NULL, false);
            }
        }
    }
}





// Pushes manual transform transform changes to the physics engine before simulation
void Scene_SyncPhysicsPreSim(Scene* scene)
{
    if (!scene)
        return;

    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (!scene->is_active_in_hierarchy[i])
            continue;

        if (!(scene->component_masks[i] & COMPONENT_TRANSFORM))
            continue;

        Transform* t = &scene->transforms[i];

        bool has_collider = (scene->component_masks[i] & COMPONENT_COLLIDER);
        bool has_rigidbody = (scene->component_masks[i] & COMPONENT_RIGIDBODY);
        
        bool is_static = has_collider && !has_rigidbody;
        bool is_kinematic = has_rigidbody && scene->rigidbodies[i].is_kinematic;
        bool is_dynamic = has_rigidbody && !scene->rigidbodies[i].is_kinematic;

        if (is_static || is_kinematic || (is_dynamic && t->is_dirty))
        {
            ColliderComponent* c = &scene->colliders[i];
            if (c->physics_handle)
            {
                Vector3 global_pos = Transform_GetGlobalPosition(t);
                Quaternion global_rot = Transform_GetGlobalRotation(t);

                Physics_SetBodyPosition(c->physics_handle, global_pos);
                Physics_SetBodyRotation(c->physics_handle, global_rot);

                if (is_dynamic)
                    Physics_SetLinearVelocity(c->physics_handle, (Vector3){0,0,0});
            }
        }
    }
}





// Steps the physics engine and dispatches collision events
void Scene_StepPhysicsAndCollisions(Scene* scene)
{
    if (!scene || !scene->physics_world)
        return;

    float fixed_dt = Time_FixedDeltaTime();
    Physics_StepSimulation(scene->physics_world, fixed_dt);

    CollisionEvent events[1024];
    int event_count = Physics_GetEvents(scene->physics_world, events, 1024);

    // Process all ENTERS and EXITS
    for (int i = 0; i < event_count; i++)
    {
        uint32_t idA = events[i].entity_a;
        uint32_t idB = events[i].entity_b;

        if (idA >= MAX_ENTITIES || idB >= MAX_ENTITIES)
            continue;

        ColliderComponent* colA = &scene->colliders[idA];
        ColliderComponent* colB = &scene->colliders[idB];

        if (events[i].type == PHYS_EVENT_ENTER)
        {
            // Add B to A
            if (!ArrayContains(colA->touching_entities, colA->touching_count, idB) && colA->touching_count < MAX_COLLISION_OVERLAPS)
            {
                colA->touching_entities[colA->touching_count++] = idB;
                DispatchCollisionEvent(scene, idA, idB, EVENT_ENTER);
            }
            // Add A to B
            if (!ArrayContains(colB->touching_entities, colB->touching_count, idA) && colB->touching_count < MAX_COLLISION_OVERLAPS)
            {
                colB->touching_entities[colB->touching_count++] = idA;
                DispatchCollisionEvent(scene, idB, idA, EVENT_ENTER);
            }
        }
        else if (events[i].type == PHYS_EVENT_EXIT)
        {
            // Remove B from A
            for (uint32_t j = 0; j < colA->touching_count; j++)
            {
                if (colA->touching_entities[j] == idB)
                {
                    colA->touching_entities[j] = colA->touching_entities[colA->touching_count - 1];
                    colA->touching_count--;
                    DispatchCollisionEvent(scene, idA, idB, EVENT_EXIT);
                    break;
                }
            }
            // Remove A from B
            for (uint32_t j = 0; j < colB->touching_count; j++)
            {
                if (colB->touching_entities[j] == idA)
                {
                    colB->touching_entities[j] = colB->touching_entities[colB->touching_count - 1];
                    colB->touching_count--;
                    DispatchCollisionEvent(scene, idB, idA, EVENT_EXIT);
                    break;
                }
            }
        }
    }

    // Dispatch STAY events for anything remaining in the array
    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (!(scene->component_masks[i] & COMPONENT_COLLIDER))
            continue;
        
        ColliderComponent* c = &scene->colliders[i];
        
        for (uint32_t j = 0; j < c->touching_count; )
        {
            uint32_t other_id = c->touching_entities[j];
            
            // Self-Cleaning: If the other entity was destroyed without firing an EXIT event, clean it up silently
            if (other_id >= MAX_ENTITIES || !(scene->component_masks[other_id] & COMPONENT_COLLIDER) || !scene->colliders[other_id].is_active)
            {
                c->touching_entities[j] = c->touching_entities[c->touching_count - 1];
                c->touching_count--;
            }
            else
            {
                DispatchCollisionEvent(scene, i, other_id, EVENT_STAY);
                j++;
            }
        }
    }
}





// Pulls transform changes back from the physics engine
void Scene_SyncPhysicsPostSim(Scene* scene)
{
    if (!scene)
        return;

    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (!scene->is_active_in_hierarchy[i]) continue;
        
        // If it has a Rigidbody, physics engine controls positions/rotations
        if ((scene->component_masks[i] & COMPONENT_RIGIDBODY) && !scene->rigidbodies[i].is_kinematic)
        {
            ColliderComponent* c = &scene->colliders[i];

            if (c->physics_handle)
            {
                Transform* t = &scene->transforms[i];

                Vector3 phys_global_pos = Physics_GetBodyPosition(c->physics_handle);
                Quaternion phys_global_rot = Physics_GetBodyRotation(c->physics_handle);

                if (t->parent_id == ENTITY_NONE)
                {
                    // If an entity has no parent, the world space is the local space
                    Transform_SetLocalPosition(t, phys_global_pos);
                    Transform_SetLocalRotation(t, phys_global_rot);
                }
                else
                {
                    // If an entity has a parent, convert global physics pos/rot to local space
                    Transform* parent_t = &scene->transforms[t->parent_id];

                    // Local position = Inverse(parent world matrix) * Global Position
                    Matrix4 inv_parent_matrix = Matrix4Inverse(parent_t->world_matrix);
                    Vector3 local_pos = Matrix4MultiplyVector3(inv_parent_matrix, phys_global_pos);

                    // Local rotation = Inverse(Parent Global Rotation) * Global Rotation
                    Quaternion parent_global_rot = Transform_GetGlobalRotation(parent_t);
                    Quaternion inv_parent_rot = QuaternionInverse(parent_global_rot);
                    Quaternion local_rot = QuaternionMultiply(inv_parent_rot, phys_global_rot);

                    Transform_SetLocalPosition(t, local_pos);
                    Transform_SetLocalRotation(t, local_rot);
                }
            }
        }
    }
}





// Returns the entity from searching by name (slow)
Entity Scene_GetEntity(Scene* scene, const char* name)
{
    if (!scene || !name)
        return (Entity){ ENTITY_NONE, NULL };

    // Search every active entity in the scene
    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        // Only check entities that actually have a name component (all entities should, but just in case)
        if (scene->component_masks[i] & COMPONENT_NAME)
        {       
            // If the strings match, return entity
            if (strcmp(scene->names[i].name, name) == 0)
            {
                return (Entity){ i, scene };
            }
        }
    }

    // If no match, return NULL entity
    return (Entity){ ENTITY_NONE, NULL }; 
}





// Returns the total number of entities that exist in a scene
uint32_t Scene_GetTotalEntityCount(Scene* scene)
{
    if (!scene)
        return 0;

    uint32_t count = 0;

    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        // If the mask is greater than 0, then the entity slot is in use
        if (scene->component_masks[i] > 0)
            count++;
    }

    return count;
}





// Returns only the number of active entities in a scene
uint32_t Scene_GetActiveEntityCount(Scene* scene)
{
    if (!scene)
        return 0;

    uint32_t count = 0;

    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        // Note: check is_active_in_hierarchy, not is_active_self.
        // An entity might be active, but have a disabled parent, which means it's also disabled
        if (scene->component_masks[i] > 0 && scene->is_active_in_hierarchy[i])
            count++;
    }

    return count;
}





// Returns an array of all entities in a scene
uint32_t Scene_GetAllEntities(Scene* scene, Entity* out_array, uint32_t max_results)
{
    if (!scene || !out_array || max_results == 0)
        return 0;
    
    uint32_t count = 0;

    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (scene->component_masks[i] != COMPONENT_NONE)
        {
            out_array[count++] = (Entity){i, scene};

            if (count >= max_results)
                break;
        }
    }

    return count;
}





// Searches the scene and fills the out_array with matching entities
uint32_t Scene_GetEntitiesWithTag(Scene* scene, const char* target_tag, Entity* out_array, uint32_t max_results)
{
    if (!scene || !out_array)
        return 0;

    uint32_t count = 0;

    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        // Stop if we filled the array
        if (count >= max_results)
            break;

        // Skip dead entities
        if (!scene->is_active_in_hierarchy[i]) continue;

        // Check if it has a tag component
        if (scene->component_masks[i] & COMPONENT_TAG)
        {
            if (strcmp(scene->tags[i].tag, target_tag) == 0)
            {
                out_array[count] = (Entity){ i, scene };
                count++;
            }
        }
    }

    return count;
}





// Sets which asset manager this scene uses for assets
void Scene_SetAssetManager(Scene* scene, AssetManager* am)
{
    if (scene)
        scene->asset_manager = am;
}





// Sets the main camera of a scene
void Scene_SetMainCamera(Scene* scene, Entity camera_entity)
{
    if (scene && Entity_IsValid(camera_entity))
    {
        scene->main_camera_id = camera_entity.id;
    }
}





// Sets the gravity vector of the scene
void Scene_SetGravity(Scene* scene, Vector3 gravity)
{
    if (!scene)
        return;

    scene->gravity = gravity;
    Physics_SetGravity(scene->physics_world, gravity);
}





// Returns the gravity vector of the scene
Vector3 Scene_GetGravity(Scene* scene)
{
    if (!scene)
        return (Vector3){0.0f, 0.0f, 0.0f};

    return scene->gravity;
}





// Shuts down the physics engine of the scene
void Scene_ShutdownPhysics(Scene* scene)
{
    if (!scene || !scene->physics_world) return;

    // Destroy all rigidbodies before destroying the world
    // Bullet will crash if world gets deleted with rigidbodies still active
    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (scene->component_masks[i] & COMPONENT_COLLIDER)
        {
            Entity e = { i, scene };
            Entity_RemovePhysics(e);
        }
    }

    Physics_ShutdownWorld(scene->physics_world);
    scene->physics_world = NULL;
}





// Deletes all entities in the destroy queue
void Scene_ProcessDestroyQueue(Scene* scene)
{
    if (!scene || scene->destroy_count == 0)
        return;
    
    // Loop through all entities to destroy
    for (uint32_t i = 0; i < scene->destroy_count; i++)
    {
        uint32_t id = scene->entities_to_destroy[i];

        // Run OnDestroy() before wiping memory
        if (scene->component_masks[id] & COMPONENT_SCRIPT)
        {
            ScriptComponent* script_comp = &scene->scripts[id];
            Entity e = { id, scene };

            for (uint32_t s = 0; s < script_comp->count; s++)
            {
                ScriptInstance* script = &script_comp->instances[s];

                if (script->has_started && script->OnDestroy != NULL)
                    script->OnDestroy(e, script->instance_data);
            }
        }

        // Cleanup physics (remove rigidbodies and colliders)
        if (scene->component_masks[id] & COMPONENT_COLLIDER)
        {
            ColliderComponent* c = &scene->colliders[id];

            if (c->physics_handle)
            {
                Physics_DestroyBody(scene->physics_world, c->physics_handle);
                c->physics_handle = NULL;
            }
        }

        // Unparent it from the hierarchy
        Entity_RemoveParent((Entity){id, scene});
        
        // Clear all masks
        scene->component_masks[id] = 0;
        scene->is_active_self[id] = false;
        scene->is_active_in_hierarchy[id] = false;
        scene->is_pending_destroy[id] = false;
        scene->layer_masks[id] = DEFAULT_ENTITY_LAYER_MASK;

        scene->names[id].name[0] = '\0';
    }

    // Reset queue for next frame
    scene->destroy_count = 0;
}





// Sets the skybox of the scene
void Scene_SetEnvironmentMap(Scene* scene, EnvironmentMap* env_map)
{
    if (!scene)
        return;

    scene->env_map = env_map;
    scene->has_env_map = (env_map != NULL);

    // Set all reflection probes in the scene as dirty
    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (scene->component_masks[i] & COMPONENT_REFLECTION_PROBE)
            ReflectionProbe_MarkDirty(&scene->reflection_probes[i]);
    }
}





// Removes the skybox from the scene
void Scene_RemoveEnvironmentMap(Scene* scene)
{
    if (!scene)
        return;
    
    scene->has_env_map = false;
    scene->env_map = NULL;

    // Set all reflection probes in the scene as dirty
    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (scene->component_masks[i] & COMPONENT_REFLECTION_PROBE)
            ReflectionProbe_MarkDirty(&scene->reflection_probes[i]);
    }
}





// Sets the scene's exposure level (brightness before tone-mapping)
void Scene_SetExposure(Scene* scene, float exposure)
{
    if (!scene)
        return;

    scene->exposure = exposure;
}





// Gets the scene's exposure level
float Scene_GetExposure(Scene* scene)
{
    if (!scene)
        return 1.0f;
    
    return scene->exposure;
}





// Performs a raycast from an origin, direction, and distance
bool Scene_Raycast(Scene* scene, Ray ray, float max_distance, RaycastHit* out_hit, CollisionMask collision_mask, bool hit_triggers)
{
    if (!scene || !scene->physics_world)
        return false;

    return Physics_Raycast(scene->physics_world, ray, max_distance, out_hit, collision_mask, hit_triggers);
}





// Performs a raycast from origin to distance. Returns all hit objects up to max_hits
int Scene_RaycastAll(Scene* scene, Ray ray, float max_distance, RaycastHit* out_hits, int max_hits, CollisionMask collision_mask, bool hit_triggers)
{
    if (!scene || !scene->physics_world)
        return 0;

    return Physics_RaycastAll(scene->physics_world, ray, max_distance, out_hits, max_hits, collision_mask, hit_triggers);
}