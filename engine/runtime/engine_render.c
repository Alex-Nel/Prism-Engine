#include "engine_runtime.h"
#include <string.h>



#define ENGINE_MAX_GATHER_PROBES 16






// Sorting function for cameras (lowest order renders first)
static int CompareCameraOrder(const void* a, const void* b)
{
    return ((ActiveCamera*)a)->render_order - ((ActiveCamera*)b)->render_order;
}





// Compares probe priority
static int CompareProbePriority(const void* a, const void* b)
{
    const ReflectionProbeData* probe_a = (const ReflectionProbeData*)a;
    const ReflectionProbeData* probe_b = (const ReflectionProbeData*)b;

    if (probe_a->priority == probe_b->priority)
        return 0;

    return probe_a->priority > probe_b->priority ? -1 : 1;
}





// Gathers all the lights in a scene and puts them into a lighting packet.
void Engine_GatherSceneLights(PrismEngine* engine, Scene* scene, RenderLighting* lighting, DirectionalLightData* dir_lights, uint32_t max_dir, PointLightData* point_lights, uint32_t max_point, SpotLightData* spot_lights, uint32_t max_spot)
{
    if (!scene || !lighting)
        return;

    uint32_t dir_count = 0, point_count = 0, spot_count = 0;
    uint32_t light_mask = COMPONENT_TRANSFORM | COMPONENT_LIGHT;
    float pi = 3.14159265359f;

    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (!scene->is_active_in_hierarchy[i] || (scene->component_masks[i] & light_mask) != light_mask)
            continue;

        Transform* t = &scene->transforms[i];
        LightComponent* l = &scene->lights[i];

        if (!l->is_active)
            continue;

        if (l->type == LIGHT_DIRECTIONAL && dir_count < max_dir)
        {
            dir_lights[dir_count].direction = Transform_GetForwardVector(t);
            dir_lights[dir_count].color = l->color;
            dir_lights[dir_count].intensity = l->intensity;
            dir_lights[dir_count].ambient_strength = l->ambient_strength;
            dir_lights[dir_count].shadow_box_size = l->shadow_box_size;
            dir_lights[dir_count].shadow_cascade_count = l->shadow_cascade_count;
            dir_lights[dir_count].shadow_max_distance = l->shadow_max_distance;
            dir_lights[dir_count].cascade_split_lambda = l->cascade_split_lambda;
            dir_lights[dir_count].cascade_blend_fraction = l->cascade_blend_fraction;
            dir_lights[dir_count].casts_shadows = l->casts_shadows;
            dir_count++;
        }
        else if (l->type == LIGHT_POINT && point_count < max_point)
        {
            point_lights[point_count].position = Transform_GetGlobalPosition(t);
            point_lights[point_count].color = l->color;
            point_lights[point_count].intensity = l->intensity;
            point_lights[point_count].constant = l->constant;
            point_lights[point_count].linear = l->linear;
            point_lights[point_count].quadratic = l->quadratic;
            point_lights[point_count].casts_shadows = l->casts_shadows;
            point_count++;
        }
        else if (l->type == LIGHT_SPOT && spot_count < max_spot)
        {
            spot_lights[spot_count].position = Transform_GetGlobalPosition(t);
            spot_lights[spot_count].direction = Transform_GetForwardVector(t);
            spot_lights[spot_count].color = l->color;
            spot_lights[spot_count].intensity = l->intensity;
            spot_lights[spot_count].constant = l->constant;
            spot_lights[spot_count].linear = l->linear;
            spot_lights[spot_count].quadratic = l->quadratic;
            spot_lights[spot_count].inner_cut_off = cosf(l->inner_cut_off * (pi / 180.0f));
            spot_lights[spot_count].outer_cut_off = cosf(l->outer_cut_off * (pi / 180.0f));
            spot_lights[spot_count].casts_shadows = l->casts_shadows;
            spot_count++;
        }
    }

    lighting->dir_lights = dir_lights;
    lighting->dir_light_count = dir_count;
    lighting->point_lights = point_lights;
    lighting->point_light_count = point_count;
    lighting->spot_lights = spot_lights;
    lighting->spot_light_count = spot_count;
}










// Gathers active local IBL probes as value data. Capture results are queried after rendering.
void Engine_GatherReflectionProbes(PrismEngine* engine, Scene* scene, RenderLighting* lighting, ReflectionProbeData* probes, uint32_t max_probes)
{
    if (!scene || !lighting || !probes)
        return;

    uint32_t count = 0;
    const uint32_t required_mask = COMPONENT_TRANSFORM | COMPONENT_REFLECTION_PROBE;

    if (max_probes == 0)
        max_probes = ENGINE_MAX_GATHER_PROBES;
    if (max_probes > ENGINE_MAX_GATHER_PROBES)
        max_probes = ENGINE_MAX_GATHER_PROBES;

    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (!scene->is_active_in_hierarchy[i] || (scene->component_masks[i] & required_mask) != required_mask)
            continue;

        ReflectionProbeComponent* probe = &scene->reflection_probes[i];
        if (!probe->is_active)
        {
            probe->dirty = true;
            probe->captured = false;
            memset(&probe->environment, 0, sizeof(probe->environment));
            continue;
        }

        Transform* transform = &scene->transforms[i];
        Vector3 world_scale = Transform_GetGlobalScale(transform);
        Vector3 world_position = Transform_GetGlobalPosition(transform);
        if (probe->captured && (fabsf(world_position.x - probe->last_capture_position.x) > 0.0001f ||
                                fabsf(world_position.y - probe->last_capture_position.y) > 0.0001f ||
                                fabsf(world_position.z - probe->last_capture_position.z) > 0.0001f))
        {
            ReflectionProbe_MarkDirty(probe);
        }

        ReflectionProbeData candidate = {0};

        candidate.entity_id = i;
        candidate.position = world_position;
        candidate.box_extents = (Vector3){
            fabsf(probe->box_extents.x * world_scale.x),
            fabsf(probe->box_extents.y * world_scale.y),
            fabsf(probe->box_extents.z * world_scale.z)
        };
        candidate.blend_distance = probe->blend_distance;
        candidate.priority = probe->priority;
        candidate.capture_resolution = probe->capture_resolution;
        candidate.revision = probe->revision;

        if (count < max_probes)
        {
            probes[count++] = candidate;
        }
        else
        {
            uint32_t lowest_index = 0;
            for (uint32_t slot = 1; slot < count; slot++)
            {
                if (probes[slot].priority < probes[lowest_index].priority)
                    lowest_index = slot;
            }

            if (candidate.priority > probes[lowest_index].priority)
                probes[lowest_index] = candidate;
        }
    }

    lighting->reflection_probes = probes;
    lighting->reflection_probe_count = count;

    qsort(probes, count, sizeof(ReflectionProbeData), CompareProbePriority);

    for (uint32_t i = 0; i < count; i++)
    {
        ReflectionProbeComponent* selected = &scene->reflection_probes[probes[i].entity_id];
        selected->last_capture_position = probes[i].position;
    }
}










// Applies reflection probe capture results from a completed frame back to the components
void Engine_ApplyFrameResults(PrismEngine* engine, Scene* scene, const RenderFrameResult* result)
{
    if (!engine || !scene || !result)
        return;

    if (result->stats.frame_id != 0)
        engine->render_worker.latest_stats = result->stats;

    for (uint32_t i = 0; i < result->probe_result_count; i++)
    {
        uint32_t entity_id = result->probe_results[i].entity_id;
        if (entity_id >= MAX_ENTITIES || !(scene->component_masks[entity_id] & COMPONENT_REFLECTION_PROBE))
            continue;
        
        ReflectionProbeComponent* component = &scene->reflection_probes[entity_id];
        if (component->revision != result->probe_results[i].revision)
            continue;

        component->environment = result->probe_results[i].environment;
        component->dirty = result->probe_results[i].dirty;
        component->captured = result->probe_results[i].captured;
    }
}










// Gathers and sorts all cameras in a scene
uint32_t Engine_GatherAndSortCameras(PrismEngine* engine, Scene* scene, ActiveCamera* active_cameras)
{
    if (!scene || !active_cameras)
        return 0;

    uint32_t camera_count = 0;
    uint32_t cam_mask = COMPONENT_TRANSFORM | COMPONENT_CAMERA;

    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (scene->is_active_in_hierarchy[i] && (scene->component_masks[i] & cam_mask) == cam_mask)
        {
            if (scene->cameras[i].is_active)
            {
                active_cameras[camera_count].entity_id = i;
                active_cameras[camera_count].render_order = scene->cameras[i].render_order;
                camera_count++;
            }
        }
    }

    qsort(active_cameras, camera_count, sizeof(ActiveCamera), CompareCameraOrder);
    
    return camera_count;
}










// Sets material properties for a render item
static void RenderItem_SetMaterial(AssetManager* am, RenderItem* item, Material* material)
{
    item->material = (MaterialHandle){0};
    item->color = (Color){1.0f, 1.0f, 1.0f, 1.0f};

    if (!material)
        return;
    
    Asset_SyncMaterialGPU(am, material);

    item->material = material->gpu_handle;
    item->color = material->properties.albedo_tint;
}










static void Extract_TryPush(RenderFrame* frame, uint32_t max, uint32_t* count, const RenderItem* item)
{
    if (*count >= max)
        return;
    
    if (RenderFrame_PushItem(frame, item))
        (*count)++;
}





static void Extract_TryPushSkinned(RenderFrame* frame, uint32_t max, uint32_t* count, RenderItem* item, Matrix4* bone_ptr)
{
    if (*count >= max)
        return;

    if (bone_ptr)
    {
        item->bone_matrices = RenderFrame_CopyBones(frame, bone_ptr);
        if (!item->bone_matrices)
            return;
    }

    Extract_TryPush(frame, max, count, item);
}










// Extracts visible scene geometry into the given RenderFrame
uint32_t Engine_GatherVisibleGeometry(PrismEngine* engine, Scene* scene, Vector3 cam_pos, uint32_t culling_masks, RenderFrame* frame, uint32_t max_items)
{
    uint32_t count = 0;
    if (!engine || !scene || !frame || max_items == 0)
        return 0;

    AssetManager* am = engine->asset_manager;

    // --- Static Meshes ---
    uint32_t req_mesh_mask = COMPONENT_TRANSFORM | COMPONENT_MESH_RENDERER;
    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (!scene->is_active_in_hierarchy[i] || (scene->component_masks[i] & req_mesh_mask) != req_mesh_mask)
            continue;
        
        MeshRendererComponent* rc = &scene->mesh_renderers[i];
        if (!rc->is_active || !rc->mesh || !rc->material || (scene->layer_masks[i] & culling_masks) == 0)
            continue;

        Transform* t = &scene->transforms[i];

        RenderItem item = {0};

        item.mesh = rc->mesh->gpu_handle;
        RenderItem_SetMaterial(am, &item, rc->material);
        item.transform = t->world_matrix;
        item.local_bounds = rc->mesh->local_bounds;
        
        if (rc->casts_shadows)
            item.flags |= RENDER_ITEM_CAST_SHADOWS;
        if (rc->receives_shadows)
            item.flags |= RENDER_ITEM_RECEIVE_SHADOWS;
        if ((scene->component_masks[i] & (COMPONENT_RIGIDBODY | COMPONENT_SCRIPT | COMPONENT_ANIMATOR)) == 0)
            item.flags |= RENDER_ITEM_PROBE_CAPTURE;

        Extract_TryPush(frame, max_items, &count, &item);
    }



    // --- Skinned Meshes ---
    uint32_t req_skin_mask = COMPONENT_TRANSFORM | COMPONENT_SKINNED_MESH_RENDERER;
    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (!scene->is_active_in_hierarchy[i] || (scene->component_masks[i] & req_skin_mask) != req_skin_mask)
            continue;

        SkinnedMeshRendererComponent* rc = &scene->skinned_mesh_renderers[i];
        if (!rc->is_active || !rc->mesh || !rc->material || (scene->layer_masks[i] & culling_masks) == 0)
            continue;

        Transform* t = &scene->transforms[i];

        Matrix4* bone_ptr = NULL;
        uint32_t anim_id = rc->root_animator_entity_id;

        if (anim_id != 0 && anim_id != ENTITY_NONE && anim_id < MAX_ENTITIES && (scene->component_masks[anim_id] & COMPONENT_ANIMATOR))
            bone_ptr = scene->animators[anim_id].final_bone_matrices;
        else if (scene->component_masks[i] & COMPONENT_ANIMATOR)
            bone_ptr = scene->animators[i].final_bone_matrices;

        RenderItem item = {0};

        item.mesh = rc->mesh->gpu_handle;
        RenderItem_SetMaterial(am, &item, rc->material);
        item.transform = t->world_matrix;
        item.local_bounds = rc->pose_bounds;
        
        if (rc->casts_shadows)
            item.flags |= RENDER_ITEM_CAST_SHADOWS;
        if (rc->receives_shadows)
            item.flags |= RENDER_ITEM_RECEIVE_SHADOWS;

        Extract_TryPushSkinned(frame, max_items, &count, &item, bone_ptr);
    }



    // --- Line Renderers ---
    uint32_t req_line_mask = COMPONENT_TRANSFORM | COMPONENT_LINE_RENDERER;
    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (!scene->is_active_in_hierarchy[i] || (scene->component_masks[i] & req_line_mask) != req_line_mask)
            continue;
        
        LineRendererComponent* line = &scene->line_renderers[i];
        if (!line->is_active || line->point_count < 2 || !line->dynamic_mesh || !line->material || (scene->layer_masks[i] & culling_masks) == 0)
            continue;

        RenderItem item = {0};

        item.mesh = line->dynamic_mesh->gpu_handle;
        RenderItem_SetMaterial(am, &item, line->material);
        item.color = line->color;
        item.transform = Matrix4Identity();
        item.local_bounds = line->dynamic_mesh->local_bounds;

        Extract_TryPush(frame, max_items, &count, &item);
    }



    // --- Sprite Renderers ---
    uint32_t req_sprite_mask = COMPONENT_TRANSFORM | COMPONENT_SPRITE_RENDERER;
    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (!scene->is_active_in_hierarchy[i] || (scene->component_masks[i] & req_sprite_mask) != req_sprite_mask)
            continue;
        
        SpriteRendererComponent* sprite = &scene->sprite_renderers[i];
        if (!sprite->is_active || !sprite->quad || !sprite->material || (scene->layer_masks[i] & culling_masks) == 0)
            continue;

        Transform* t = &scene->transforms[i];

        Vector3 sprite_pos = Transform_GetGlobalPosition(t);
        float dx = cam_pos.x - sprite_pos.x;
        float dy = cam_pos.y - sprite_pos.y;
        float dz = cam_pos.z - sprite_pos.z;
        float dist_sq = (dx * dx) + (dy * dy) + (dz * dz);

        float aspect_x = 1.0f;
        Texture* albedo = sprite->material->albedo_texture;
        if (albedo && albedo->height > 0)
            aspect_x = (float)albedo->width / (float)albedo->height;
        
        Matrix4 aspect_matrix = Matrix4Identity();
        aspect_matrix.m00 = aspect_x;
        
        Matrix4 final_sprite_matrix = Matrix4Multiply(t->world_matrix, aspect_matrix);

        RenderItem item = {0};

        item.mesh = sprite->quad->gpu_handle;
        RenderItem_SetMaterial(am, &item, sprite->material);
        item.color = sprite->color;
        item.transform = final_sprite_matrix;
        item.local_bounds = sprite->quad->local_bounds;
        item.depth_distance = dist_sq;
        item.flags = RENDER_ITEM_TRANSPARENT;

        Extract_TryPush(frame, max_items, &count, &item);
    }



    // --- Text Renderers ---
    uint32_t req_text_mask = COMPONENT_TRANSFORM | COMPONENT_TEXT_RENDERER;
    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (!scene->is_active_in_hierarchy[i] || (scene->component_masks[i] & req_text_mask) != req_text_mask)
            continue;

        TextRendererComponent* text = &scene->text_renderers[i];
        if (!text->is_active || text->size_scale <= 0.0f || !text->dynamic_mesh || !text->material || text->dynamic_mesh->index_count == 0 || (scene->layer_masks[i] & culling_masks) == 0)
            continue;
        
        Transform* t = &scene->transforms[i];
        
        Vector3 text_pos = Transform_GetGlobalPosition(t);
        float dx = cam_pos.x - text_pos.x;
        float dy = cam_pos.y - text_pos.y;
        float dz = cam_pos.z - text_pos.z;
        float size_scale = text->size_scale > 2.0f ? 2.0f : text->size_scale;
        
        Matrix4 scale_matrix = Matrix4Identity();
        scale_matrix.m00 = size_scale;
        scale_matrix.m11 = size_scale;
        scale_matrix.m22 = size_scale;
        
        RenderItem item = {0};
        
        item.mesh = text->dynamic_mesh->gpu_handle;
        RenderItem_SetMaterial(am, &item, text->material);
        item.color = text->scope.color;
        item.transform = Matrix4Multiply(t->world_matrix, scale_matrix);
        item.local_bounds = text->dynamic_mesh->local_bounds;
        item.depth_distance = (dx * dx) + (dy * dy) + (dz * dz);
        item.flags = RENDER_ITEM_TRANSPARENT;
        item.flags |= text->is_lit ? RENDER_ITEM_RECEIVE_SHADOWS : RENDER_ITEM_UNLIT;
        if (text->scope.font && text->scope.font->is_sdf)
            item.flags |= RENDER_ITEM_SDF_ALPHA;
        
        Extract_TryPush(frame, max_items, &count, &item);
    }

    return count;
}















// Resolves a camera's normalized viewport rectangle [0, 1] into pixel coordinates for the output frame
static void Engine_ResolveCameraViewport(CameraComponent* cam, uint32_t frame_width, uint32_t frame_height)
{
    if (!cam || frame_width == 0 || frame_height == 0)
        return;

    float rx = cam->viewport_rect_x;
    float ry = cam->viewport_rect_y;
    float rw = cam->viewport_rect_width;
    float rh = cam->viewport_rect_height;
    
    // Treat a completely zero-initialized rect (e.g., temporary cameras) as full-frame
    if (rx == 0.0f && ry == 0.0f && rw <= 0.0f && rh <= 0.0f)
    {
        rw = 1.0f;
        rh = 1.0f;
    }
    
    if (rx < 0.0f) rx = 0.0f;
    if (rx > 1.0f) rx = 1.0f;
    if (ry < 0.0f) ry = 0.0f;
    if (ry > 1.0f) ry = 1.0f;
    if (rw < 0.0f) rw = 0.0f;
    if (rh < 0.0f) rh = 0.0f;
    
    if (rx + rw > 1.0f) rw = 1.0f - rx;
    if (ry + rh > 1.0f) rh = 1.0f - ry;
    
    uint32_t px = (uint32_t)(rx * (float)frame_width + 0.5f);
    uint32_t py = (uint32_t)(ry * (float)frame_height + 0.5f);
    uint32_t px2 = (uint32_t)((rx + rw) * (float)frame_width + 0.5f);
    uint32_t py2 = (uint32_t)((ry + rh) * (float)frame_height + 0.5f);
    
    if (px > frame_width) px = frame_width;
    if (py > frame_height) py = frame_height;
    if (px2 > frame_width) px2 = frame_width;
    if (py2 > frame_height) py2 = frame_height;
    
    cam->viewport_x = px;
    cam->viewport_y = py;
    cam->viewport_width = (px2 > px) ? (px2 - px) : 0;
    cam->viewport_height = (py2 > py) ? (py2 - py) : 0;
}





// Fills the frame's shadow camera fields from a camera and its transform
static void Engine_SetShadowCamera(RenderFrame* frame, Transform* cam_transform, const CameraComponent* cam)
{
    frame->shadow_camera_pos = Transform_GetGlobalPosition(cam_transform);
    frame->camera_forward = Transform_GetForwardVector(cam_transform);
    frame->camera_right = Transform_GetRightVector(cam_transform);
    frame->camera_up = Transform_GetUpVector(cam_transform);
    frame->camera_near = cam->nearZ;
    frame->camera_far = cam->farZ;
    frame->camera_fov = cam->fov;
    if (cam->viewport_height > 0 && cam->viewport_width > 0)
        frame->camera_aspect = (float)cam->viewport_width / (float)cam->viewport_height;
}





// Sizes a camera to the frame, then appends its view and visible geometry
static void Engine_AppendView(PrismEngine* engine, Scene* scene, RenderFrame* frame, Transform* cam_transform, CameraComponent* cam_comp, uint32_t max_items)
{
    if (frame->view_count >= RENDER_FRAME_MAX_VIEWS)
        return;

    Vector3 global_pos = Transform_GetGlobalPosition(cam_transform);
    Engine_ResolveCameraViewport(cam_comp, frame->width, frame->height);

    uint32_t viewport_w = cam_comp->viewport_width;
    uint32_t viewport_h = cam_comp->viewport_height;
    if (viewport_w == 0 || viewport_h == 0)
        return;

    RenderFrameView* view_slot = RenderFrame_PushView(frame);
    if (!view_slot)
        return;
    
    view_slot->item_start = frame->item_count;
    view_slot->field_of_view = cam_comp->fov;
    view_slot->near_plane = cam_comp->nearZ;
    view_slot->far_plane = cam_comp->farZ;

    view_slot->view.view_matrix = Matrix4Inverse(cam_transform->world_matrix);
    view_slot->view.projection_matrix = Camera_GetProjectionMatrix(cam_comp);
    view_slot->view.camera_pos = global_pos;
    view_slot->view.has_env_map = (cam_comp->clear_flags & CLEAR_COLOR) ? scene->has_env_map : false;
    view_slot->view.window_width = frame->width > 0 ? frame->width : viewport_w;
    view_slot->view.window_height = frame->height > 0 ? frame->height : viewport_h;
    view_slot->view.viewport_x = cam_comp->viewport_x;
    view_slot->view.viewport_y = cam_comp->viewport_y;
    view_slot->view.viewport_width = viewport_w;
    view_slot->view.viewport_height = viewport_h;
    view_slot->view.clear_flags = (RenderClearFlags)cam_comp->clear_flags;
    view_slot->view.clear_color = scene->background_color;
    view_slot->view.target = engine->host.output_target;
    
    uint32_t gathered = Engine_GatherVisibleGeometry(engine, scene, global_pos, cam_comp->culling_masks, frame, max_items);
    view_slot->item_count = gathered;
}





// Builds an immutable render snapshot from the current scene state.
void Engine_BuildRenderFrame(PrismEngine* engine, Scene* scene, RenderFrame* frame)
{
    if (!engine || !scene || !frame)
        return;

    RenderFrame_Reset(frame);
    frame->frame_id = ++engine->render_worker.frame_counter;

    Engine_GetOutputSize(engine, &frame->width, &frame->height);

    // Make an empty render packet to send to the renderer
    RendererSettings cur_settings = Render_GetSettings(engine->renderer);
    frame->enable_ssao = cur_settings.enable_ssao;
    frame->global_ambient_color = scene->ambient_color;
    frame->global_ambient_illumination = scene->ambient_illumination;
    frame->exposure = scene->exposure;
    frame->gamma = 2.2f;
    if (cur_settings.gamma > 0.01f)
        frame->gamma = cur_settings.gamma;
    
    frame->has_probe_source_env_map = scene->has_env_map;
    if (scene->has_env_map && scene->env_map)
    {
        frame->env_map = scene->env_map->gpu_handle;
        frame->probe_source_env_map = scene->env_map->gpu_handle;
    }

    // --- Get all Point Lights from the ECS ---
    RenderLighting lighting = {0};
    Engine_GatherSceneLights(engine, scene, &lighting,
        frame->dir_lights, RENDER_FRAME_MAX_DIR_LIGHTS,
        frame->point_lights, RENDER_FRAME_MAX_POINT_LIGHTS,
        frame->spot_lights, RENDER_FRAME_MAX_SPOT_LIGHTS);
    frame->dir_light_count = lighting.dir_light_count;
    frame->point_light_count = lighting.point_light_count;
    frame->spot_light_count = lighting.spot_light_count;


    // Fill the packet with all the lights in the scene
    uint32_t probe_cap = cur_settings.max_reflection_probes;
    if (probe_cap > RENDER_FRAME_MAX_PROBES)
        probe_cap = RENDER_FRAME_MAX_PROBES;
    Engine_GatherReflectionProbes(engine, scene, &lighting, frame->reflection_probes, probe_cap);
    frame->reflection_probe_count = lighting.reflection_probe_count;

    frame->camera_aspect = 1.0f;
    if (frame->height > 0)
        frame->camera_aspect = (float)frame->width / (float)frame->height;
    

    uint32_t max_items = cur_settings.max_draw_items;
    if (max_items == 0 || max_items > RENDER_FRAME_MAX_ITEMS_PER_VIEW)
        max_items = RENDER_FRAME_MAX_ITEMS_PER_VIEW;


    // The override camera is a temporary, so the scene's cameras are left untouched
    if (engine->host.has_camera_override)
    {
        const EngineCameraOverride* camera = &engine->host.camera_override;

        CameraComponent cam_comp = {0};

        cam_comp.is_active = true;
        cam_comp.fov = camera->fov;
        cam_comp.nearZ = camera->near_z;
        cam_comp.farZ = camera->far_z;
        cam_comp.culling_masks = camera->culling_masks;
        cam_comp.clear_flags = CLEAR_COLOR | CLEAR_DEPTH;
        cam_comp.viewport_rect_x = 0.0f;
        cam_comp.viewport_rect_y = 0.0f;
        cam_comp.viewport_rect_width = 1.0f;
        cam_comp.viewport_rect_height = 1.0f;
        Engine_ResolveCameraViewport(&cam_comp, frame->width, frame->height);
        
        Transform cam_transform = {0};
        cam_transform.world_matrix = Matrix4CreateTransform(camera->position, camera->rotation, (Vector3){1.0f, 1.0f, 1.0f});
        
        Engine_SetShadowCamera(frame, &cam_transform, &cam_comp);
        Engine_AppendView(engine, scene, frame, &cam_transform, &cam_comp, max_items);
    }
    else
    {
        // Gather and sort cameras
        ActiveCamera active_cameras[MAX_ENTITIES];
        uint32_t camera_count = Engine_GatherAndSortCameras(engine, scene, active_cameras);
        if (camera_count > RENDER_FRAME_MAX_VIEWS)
            camera_count = RENDER_FRAME_MAX_VIEWS;

        // Shadows follow the main camera, or the first active camera when the scene has no valid main camera
        uint32_t shadow_cam_id = scene->main_camera_id;
        if (shadow_cam_id < MAX_ENTITIES && (scene->component_masks[shadow_cam_id] & COMPONENT_CAMERA))
        {
            // Keeps the main camera sized to the output even when inactive, for screen-point raycasts
            Engine_ResolveCameraViewport(&scene->cameras[shadow_cam_id], frame->width, frame->height);
        }
        else
        {
            shadow_cam_id = camera_count > 0 ? active_cameras[0].entity_id : ENTITY_NONE;
            if (shadow_cam_id != ENTITY_NONE)
                Engine_ResolveCameraViewport(&scene->cameras[shadow_cam_id], frame->width, frame->height);
        }

        if (shadow_cam_id != ENTITY_NONE)
            Engine_SetShadowCamera(frame, &scene->transforms[shadow_cam_id], &scene->cameras[shadow_cam_id]);

        for (uint32_t c = 0; c < camera_count; c++)
        {
            uint32_t cam_id = active_cameras[c].entity_id;
            Engine_AppendView(engine, scene, frame, &scene->transforms[cam_id], &scene->cameras[cam_id], max_items);
        }
    }

    // Source pointers are extraction-only deduplication keys, never render data.
    RenderFrame_ClearBoneKeys(frame);
}










// Builds and submits an immutable world/UI snapshot to the render thread
void Engine_RenderScene(PrismEngine* engine)
{
    if (!engine || !engine->active_scene || !engine->renderer)
        return;

    Scene* scene = engine->active_scene;

    // Two occupied slots create back-pressure until the oldest result is applied
    while (!RenderFrameQueue_HasFreeSlot(&engine->render_worker.frame_queue))
    {
        uint32_t completed_slot = 0;
        const RenderFrameResult* completed = NULL;
        if (!RenderFrameQueue_AcquireCompleted(&engine->render_worker.frame_queue, true, &completed_slot, &completed))
            return;

        Scene* completed_scene = (Scene*)engine->render_worker.frame_queue.scene_identities[completed_slot];
        if (completed_scene && completed_scene == engine->active_scene && completed->frame_id > engine->render_worker.last_applied_frame)
        {
            Engine_ApplyFrameResults(engine, completed_scene, completed);
            engine->render_worker.last_applied_frame = completed->frame_id;
        }

        RenderFrameQueue_ReleaseCompleted(&engine->render_worker.frame_queue, completed_slot);
    }

    RenderFrame* write_frame = RenderFrameQueue_BeginWrite(&engine->render_worker.frame_queue);
    if (!write_frame)
        return;
    Engine_BuildRenderFrame(engine, scene, write_frame);

    // Copy both UI systems into storage owned by the same immutable frame slot
    RetainedUI_UpdateLayout(scene, write_frame->width, write_frame->height);
    RetainedUI_BuildOverlay(scene);

    if (!OverlayDrawList_Copy(&write_frame->retained_ui, &scene->ui_state.draw_list))
        Log_Warning("Failed to snapshot retained UI draw data");
    
    if (!UI_BuildDrawList(&write_frame->immediate_ui))
        Log_Warning("Failed to snapshot immediate UI draw data");

    bool committed = RenderFrameQueue_CommitWrite(&engine->render_worker.frame_queue, scene);
    
    // Hosted engines have no render worker, so the frame is drawn now on the host's context
    if (committed && engine->is_hosted)
    {
        EngineRenderThread_RenderInline(engine);
        EngineRenderThread_PumpCompletions(engine);
    }
}