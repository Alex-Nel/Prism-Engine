#include "render_frame.h"
#include <stdlib.h>
#include <string.h>





// Resets frame fields and counts while keeping allocated backing buffers for reuse
void RenderFrame_Reset(RenderFrame* frame)
{
    if (!frame)
        return;

    frame->frame_id = 0;
    frame->width = 0;
    frame->height = 0;
    frame->dir_light_count = 0;
    frame->point_light_count = 0;
    frame->spot_light_count = 0;
    frame->reflection_probe_count = 0;
    frame->shadow_camera_pos = (Vector3){0};
    frame->camera_forward = (Vector3){0};
    frame->camera_right = (Vector3){0};
    frame->camera_up = (Vector3){0};
    frame->camera_near = 0.0f;
    frame->camera_far = 0.0f;
    frame->camera_fov = 0.0f;
    frame->camera_aspect = 0.0f;
    frame->enable_ssao = false;
    frame->global_ambient_color = (Color){0};
    frame->global_ambient_illumination = 0.0f;
    frame->gamma = 0.0f;
    frame->exposure = 0.0f;
    frame->env_map = (EnvironmentMapHandle){0};
    frame->has_probe_source_env_map = false;
    frame->probe_source_env_map = (EnvironmentMapHandle){0};
    frame->item_count = 0;
    frame->bone_slot_count = 0;
    frame->view_count = 0;
    OverlayDrawList_Reset(&frame->retained_ui);
    OverlayDrawList_Reset(&frame->immediate_ui);
}





// Releases all dynamically allocated buffers owned by the frame and zeroes the struct
void RenderFrame_Free(RenderFrame* frame)
{
    if (!frame)
        return;

    free(frame->items);
    free(frame->views);

    if (frame->bone_chunks)
    {
        for (uint32_t i = 0; i < frame->bone_chunk_capacity; i++)
            free(frame->bone_chunks[i]);

        free(frame->bone_chunks);
    }

    free(frame->bone_source_keys);

    OverlayDrawList_Free(&frame->retained_ui);
    OverlayDrawList_Free(&frame->immediate_ui);

    memset(frame, 0, sizeof(*frame));
}





// Ensures space for at least min_capacity render items
bool RenderFrame_ReserveItems(RenderFrame* frame, uint32_t min_capacity)
{
    if (!frame)
        return false;

    if (min_capacity <= frame->item_capacity)
        return true;

    uint32_t new_capacity = frame->item_capacity ? frame->item_capacity : 256;
    while (new_capacity < min_capacity)
        new_capacity *= 2;

    RenderItem* new_items = (RenderItem*)realloc(frame->items, sizeof(RenderItem) * new_capacity);
    if (!new_items)
        return false;

    frame->items = new_items;
    frame->item_capacity = new_capacity;
    return true;
}





// Appends a render item to the frame, growing the backing buffer if needed
bool RenderFrame_PushItem(RenderFrame* frame, const RenderItem* item)
{
    if (!frame || !item)
        return false;

    if (frame->item_count >= frame->item_capacity)
    {
        uint32_t next_cap = frame->item_capacity ? frame->item_capacity * 2 : 256;
        if (!RenderFrame_ReserveItems(frame, next_cap))
            return false;
    }

    frame->items[frame->item_count++] = *item;
    return true;
}





// Appends a zeroed view slot to the frame, growing the backing buffer if needed
RenderFrameView* RenderFrame_PushView(RenderFrame* frame)
{
    if (!frame)
        return NULL;

    if (frame->view_count >= frame->view_capacity)
    {
        uint32_t new_capacity = frame->view_capacity ? frame->view_capacity * 2 : 4;
        RenderFrameView* new_views = (RenderFrameView*)realloc(frame->views, sizeof(RenderFrameView) * new_capacity);
        if (!new_views)
            return NULL;

        frame->views = new_views;
        frame->view_capacity = new_capacity;
    }

    RenderFrameView* slot = &frame->views[frame->view_count++];
    memset(slot, 0, sizeof(*slot));

    return slot;
}





// Copies (or deduplicates) a skeleton's bone matrices into pointer-stable frame storage
Matrix4* RenderFrame_CopyBones(RenderFrame* frame, const Matrix4* source_bones)
{
    if (!frame || !source_bones)
        return NULL;

    // Deduplicate identical source skeletons within the same frame
    for (uint32_t slot = 0; slot < frame->bone_slot_count; slot++)
    {
        if (frame->bone_source_keys[slot] == source_bones)
        {
            uint32_t chunk = slot / RENDER_FRAME_BONE_CHUNK_SIZE;
            uint32_t offset = slot % RENDER_FRAME_BONE_CHUNK_SIZE;
            return frame->bone_chunks[chunk] + (offset * MAX_BONES);
        }
    }

    uint32_t slot = frame->bone_slot_count;
    uint32_t chunk = slot / RENDER_FRAME_BONE_CHUNK_SIZE;
    uint32_t offset = slot % RENDER_FRAME_BONE_CHUNK_SIZE;

    if (chunk >= frame->bone_chunk_capacity)
    {
        uint32_t new_chunk_cap = frame->bone_chunk_capacity ? frame->bone_chunk_capacity * 2 : 4;
        Matrix4** new_chunks = (Matrix4**)realloc(frame->bone_chunks, sizeof(Matrix4*) * new_chunk_cap);

        if (!new_chunks)
            return NULL;
        
        frame->bone_chunks = new_chunks;
        for (uint32_t i = frame->bone_chunk_capacity; i < new_chunk_cap; i++)
            frame->bone_chunks[i] = NULL;

        const Matrix4** new_keys = (const Matrix4**)realloc(frame->bone_source_keys, sizeof(const Matrix4*) * new_chunk_cap * RENDER_FRAME_BONE_CHUNK_SIZE);
        if (!new_keys)
            return NULL;
        
        frame->bone_source_keys = new_keys;
        frame->bone_chunk_capacity = new_chunk_cap;
    }

    if (!frame->bone_chunks[chunk])
    {
        frame->bone_chunks[chunk] = (Matrix4*)malloc(sizeof(Matrix4) * MAX_BONES * RENDER_FRAME_BONE_CHUNK_SIZE);

        if (!frame->bone_chunks[chunk])
            return NULL;
        
        if (chunk + 1 > frame->bone_chunk_count)
            frame->bone_chunk_count = chunk + 1;
    }

    Matrix4* dst = frame->bone_chunks[chunk] + (offset * MAX_BONES);
    memcpy(dst, source_bones, sizeof(Matrix4) * MAX_BONES);
    
    frame->bone_source_keys[slot] = source_bones;
    frame->bone_slot_count++;

    return dst;
}





// Clears extraction-only bone deduplication keys after frame construction finishes
void RenderFrame_ClearBoneKeys(RenderFrame* frame)
{
    if (!frame || !frame->bone_source_keys || frame->bone_slot_count == 0)
        return;

    memset(frame->bone_source_keys, 0, sizeof(const Matrix4*) * frame->bone_slot_count);
}





// Fills a render frame with lighting information
void RenderFrame_FillLighting(const RenderFrame* frame, RenderLighting* out)
{
	if (!frame || !out)
        return;

    memset(out, 0, sizeof(RenderLighting));
    
    out->dir_lights = (DirectionalLightData*)frame->dir_lights;
    out->dir_light_count = frame->dir_light_count;
    
    out->point_lights = (PointLightData*)frame->point_lights;
    out->point_light_count = frame->point_light_count;
    
    out->spot_lights = (SpotLightData*)frame->spot_lights;
    out->spot_light_count = frame->spot_light_count;
    
    out->reflection_probes = frame->reflection_probes;
    out->reflection_probe_count = frame->reflection_probe_count;
    
    out->shadow_camera_pos = frame->shadow_camera_pos;
    out->camera_forward = frame->camera_forward;
    out->camera_right = frame->camera_right;
    out->camera_up = frame->camera_up;
    out->camera_near = frame->camera_near;
    out->camera_far = frame->camera_far;
    out->camera_fov = frame->camera_fov;
    out->camera_aspect = frame->camera_aspect;
    
    out->enable_ssao = frame->enable_ssao;
    out->global_ambient_color = frame->global_ambient_color;
    out->global_ambient_illumination = frame->global_ambient_illumination;
    out->gamma = frame->gamma;
    out->exposure = frame->exposure;
    out->env_map = frame->env_map;
    out->has_probe_source_env_map = frame->has_probe_source_env_map;
    out->probe_source_env_map = frame->probe_source_env_map;
}