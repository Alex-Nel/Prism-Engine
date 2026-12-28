#include "opengl_internal.h"
#include "core/frustum_core.h"
#include "render/shadow_cascades.h"
#include <stdio.h>





#define OPENGL_FORWARD_MAX_POINT_LIGHTS 8
#define OPENGL_FORWARD_MAX_SPOT_LIGHTS 8





// Struct for a local light
typedef struct GLLocalLightCandidate
{
    uint32_t source_index;
    float score;
    bool is_spot;
} GLLocalLightCandidate;





// Poll all timers
static void OpenGL_StatsPollTimers(OpenGL_Backend* internal)
{
    GLRendererStats* stats = &internal->stats;

    for (uint32_t slot_index = 0; slot_index < OPENGL_GPU_QUERY_RING_SIZE; slot_index++)
    {
        GLGpuTimerSlot* slot = &stats->timer_slots[slot_index];
        if (!slot->pending)
            continue;

        bool ready = true;
        for (uint32_t view = 0; view < RENDER_FRAME_MAX_VIEWS && ready; view++)
        {
            for (uint32_t pass = 0; pass < RENDER_TIMED_PASS_COUNT; pass++)
            {
                if (!slot->issued[view][pass])
                    continue;

                GLint available = GL_FALSE;
                glGetQueryObjectiv(slot->queries[view][pass], GL_QUERY_RESULT_AVAILABLE, &available);
                if (available != GL_TRUE)
                {
                    ready = false;
                    break;
                }
            }
        }

        if (!ready)
            continue;
        
        RenderStats resolved = {0};
        resolved.gpu_timing_frame_id = slot->frame_id;
        for (uint32_t view = 0; view < RENDER_FRAME_MAX_VIEWS; view++)
        {
            for (uint32_t pass = 0; pass < RENDER_TIMED_PASS_COUNT; pass++)
            {
                if (!slot->issued[view][pass])
                    continue;

                GLuint64 elapsed_ns = 0;
                glGetQueryObjectui64v(slot->queries[view][pass], GL_QUERY_RESULT, &elapsed_ns);
                resolved.gpu_time_ms[pass] += (double)elapsed_ns / 1000000.0;
                resolved.gpu_time_valid[pass] = true;
            }
        }

        if (resolved.gpu_timing_frame_id >= stats->latest_gpu.gpu_timing_frame_id)
            stats->latest_gpu = resolved;
        
        slot->pending = false;
        memset(slot->issued, 0, sizeof(slot->issued));
    }
}





// Initializes all stats
void OpenGL_StatsInit(OpenGL_Backend* internal)
{
    if (!internal)
        return;

    memset(&internal->stats, 0, sizeof(internal->stats));
    internal->stats.active_timer_slot = -1;
    for (uint32_t slot = 0; slot < OPENGL_GPU_QUERY_RING_SIZE; slot++)
    {
        for (uint32_t view = 0; view < RENDER_FRAME_MAX_VIEWS; view++)
            glGenQueries(RENDER_TIMED_PASS_COUNT, internal->stats.timer_slots[slot].queries[view]);
    }
}





// Shuts down stats gathering
void OpenGL_StatsShutdown(OpenGL_Backend* internal)
{
    if (!internal)
        return;
    
    for (uint32_t slot = 0; slot < OPENGL_GPU_QUERY_RING_SIZE; slot++)
    {
        for (uint32_t view = 0; view < RENDER_FRAME_MAX_VIEWS; view++)
            glDeleteQueries(RENDER_TIMED_PASS_COUNT, internal->stats.timer_slots[slot].queries[view]);
    }
    
    memset(&internal->stats, 0, sizeof(internal->stats));
}





// Resets the statistics to begin a new frame
static void OpenGL_StatsBeginFrame(OpenGL_Backend* internal, uint64_t frame_id)
{
    GLRendererStats* stats = &internal->stats;
    OpenGL_StatsPollTimers(internal);

    memset(&stats->current, 0, sizeof(stats->current));
    stats->current.frame_id = frame_id;
    stats->current.gpu_timing_frame_id = stats->latest_gpu.gpu_timing_frame_id;
    memcpy(stats->current.gpu_time_ms, stats->latest_gpu.gpu_time_ms, sizeof(stats->current.gpu_time_ms));
    memcpy(stats->current.gpu_time_valid, stats->latest_gpu.gpu_time_valid, sizeof(stats->current.gpu_time_valid));
    
    stats->active_timer_slot = -1;
    for (uint32_t slot = 0; slot < OPENGL_GPU_QUERY_RING_SIZE; slot++)
    {
        if (!stats->timer_slots[slot].pending)
        {
            stats->active_timer_slot = (int32_t)slot;
            stats->timer_slots[slot].frame_id = frame_id;
            memset(stats->timer_slots[slot].issued, 0, sizeof(stats->timer_slots[slot].issued));
            break;
        }
    }
    
    stats->current_view = 0;
    stats->frame_active = true;
    stats->pass_active = false;
}





// Begins the view for the stats
static void OpenGL_StatsBeginView(OpenGL_Backend* internal, uint32_t view_index)
{
    internal->stats.current_view = view_index;
    internal->stats.current.view_count++;
}





// Begins gathering stats for a given pass
static void OpenGL_StatsBeginPass(OpenGL_Backend* internal, RenderTimedPass pass)
{
    GLRendererStats* stats = &internal->stats;
    if (!stats->frame_active || stats->pass_active || stats->active_timer_slot < 0 || stats->current_view >= RENDER_FRAME_MAX_VIEWS)
        return;

    GLGpuTimerSlot* slot = &stats->timer_slots[stats->active_timer_slot];
    glBeginQuery(GL_TIME_ELAPSED, slot->queries[stats->current_view][pass]);
    
    slot->issued[stats->current_view][pass] = true;
    stats->active_pass = pass;
    stats->pass_active = true;
}





// Ends gathering stats for the active pass
static void OpenGL_StatsEndPass(OpenGL_Backend* internal)
{
    if (!internal->stats.pass_active)
        return;

    glEndQuery(GL_TIME_ELAPSED);
    internal->stats.pass_active = false;
}





// Ends gathering states for the current frame
static void OpenGL_StatsEndFrame(OpenGL_Backend* internal)
{
    GLRendererStats* stats = &internal->stats;
    if (stats->pass_active)
        OpenGL_StatsEndPass(internal);

    if (stats->active_timer_slot >= 0)
    {
        GLGpuTimerSlot* slot = &stats->timer_slots[stats->active_timer_slot];
        for (uint32_t view = 0; view < RENDER_FRAME_MAX_VIEWS && !slot->pending; view++)
        {
            for (uint32_t pass = 0; pass < RENDER_TIMED_PASS_COUNT; pass++)
            {
                if (slot->issued[view][pass])
                {
                    slot->pending = true;
                    break;
                }
            }
        }
    }

    stats->published = stats->current;
    stats->frame_active = false;
    stats->active_timer_slot = -1;
}





// Tracks the given elements before drawing them
static void OpenGL_TrackedDrawElements(OpenGL_Backend* internal, GLenum mode, GLsizei count, GLenum type, const void* indices)
{
    if (internal->stats.frame_active)
    {
        internal->stats.current.draw_calls++;
        if (mode == GL_TRIANGLES && count > 0)
            internal->stats.current.triangles += (uint64_t)count / 3u;
    }

    glDrawElements(mode, count, type, indices);
}





// Tracks given arrays before drawing them
static void OpenGL_TrackedDrawArrays(OpenGL_Backend* internal, GLenum mode, GLint first, GLsizei count)
{
    if (internal->stats.frame_active)
    {
        internal->stats.current.draw_calls++;
        if (mode == GL_TRIANGLES && count > 0)
            internal->stats.current.triangles += (uint64_t)count / 3u;
    }

    glDrawArrays(mode, first, count);
}










// Extracts the view frustum from a render state
static Frustum OpenGL_ExtractViewFrustum(const RenderState* state)
{
    Matrix4 view_proj = Matrix4Multiply(state->projection_matrix, state->view_matrix);
    return Frustum_ExtractFromMatrix(view_proj);
}





// Returns whether an item is in a specific frustum
static bool OpenGL_ItemInFrustum(const RenderItem* item, Frustum* frustum)
{
    return Frustum_ContainsAABB(frustum, item->local_bounds, item->transform);
}





// Computes the effective radius used by local-light volume rendering.
static float OpenGL_LocalLightRadius(Color color, float intensity, float constant, float linear, float quadratic)
{
    float max_color = fmaxf(fmaxf(color.r, color.g), color.b) * fmaxf(intensity, 0.0f);
    if (max_color <= 0.0f)
        return 0.0f;

    const float threshold = (256.0f / 5.0f) * max_color;
    if (quadratic > 0.0001f)
    {
        float discriminant = linear * linear - 4.0f * quadratic * (constant - threshold);
        if (discriminant <= 0.0f)
            return 0.0f;

        return fmaxf(0.0f, (-linear + sqrtf(discriminant)) / (2.0f * quadratic));
    }

    if (linear > 0.0001f)
        return fmaxf(0.0f, (threshold - constant) / linear);
    
    return 50.0f;
}





// Determines if a sphere intersects with a given frustum
static bool OpenGL_SphereIntersectsFrustum(const Frustum* frustum, Vector3 center, float radius)
{
    for (uint32_t i = 0; i < 6; i++)
    {
        const FrustumPlane* plane = &frustum->planes[i];
        
        float distance = Vector3Dot(plane->normal, center) + plane->distance;
        if (distance < -radius)
            return false;
    }

    return true;
}





// Comparison function for local light candidates
static int OpenGL_CompareLocalLightCandidates(const void* a, const void* b)
{
    const GLLocalLightCandidate* light_a = (const GLLocalLightCandidate*)a;
    const GLLocalLightCandidate* light_b = (const GLLocalLightCandidate*)b;

    if (light_a->score > light_b->score) return -1;
    if (light_a->score < light_b->score) return 1;
    if (light_a->is_spot != light_b->is_spot) return (int)light_a->is_spot - (int)light_b->is_spot;
    if (light_a->source_index < light_b->source_index) return -1;
    if (light_a->source_index > light_b->source_index) return 1;
    
    return 0;
}





// Frustum-culls and ranks point/spot lights for the current view, then compacts the selected lights so every shadow and lighting consumer shares the same order.
static void OpenGL_ApplyLocalLightBudget(OpenGL_Backend* internal)
{
    GLLocalLightCandidate candidates[MAX_POINT_LIGHTS + MAX_SPOT_LIGHTS];
    PointLightData selected_points[MAX_POINT_LIGHTS];
    SpotLightData selected_spots[MAX_SPOT_LIGHTS];

    uint32_t candidate_count = 0;
    Frustum frustum = OpenGL_ExtractViewFrustum(&internal->state);
    Vector3 camera = internal->state.camera_pos;
    uint32_t considered_count = internal->state.point_light_count + internal->state.spot_light_count;
    

    // Loop through all point lights
    for (uint32_t i = 0; i < internal->state.point_light_count; i++)
    {
        const PointLightData* light = &internal->state.point_lights[i];

        float radius = OpenGL_LocalLightRadius(light->color, light->intensity, light->constant, light->linear, light->quadratic);
        if (radius <= 0.0f || !OpenGL_SphereIntersectsFrustum(&frustum, light->position, radius * 1.2f))
            continue;
        
        float distance_to_volume = fmaxf(0.0f, Vector3Distance(light->position, camera) - radius);
        float power = fmaxf(fmaxf(light->color.r, light->color.g), light->color.b) * fmaxf(light->intensity, 0.0f);
        float score = power / (1.0f + distance_to_volume * distance_to_volume);
        
        if (light->casts_shadows)
            score *= 1.05f;
        
        candidates[candidate_count++] = (GLLocalLightCandidate){i, score, false};
    }


    // Loop through all spot lights
    for (uint32_t i = 0; i < internal->state.spot_light_count; i++)
    {
        const SpotLightData* light = &internal->state.spot_lights[i];

        float radius = OpenGL_LocalLightRadius(light->color, light->intensity, light->constant, light->linear, light->quadratic);
        if (radius <= 0.0f || !OpenGL_SphereIntersectsFrustum(&frustum, light->position, radius * 1.2f))
            continue;
        
        float distance_to_volume = fmaxf(0.0f, Vector3Distance(light->position, camera) - radius);
        float power = fmaxf(fmaxf(light->color.r, light->color.g), light->color.b) * fmaxf(light->intensity, 0.0f);
        float score = power / (1.0f + distance_to_volume * distance_to_volume);
        
        if (light->casts_shadows)
            score *= 1.05f;
        
        candidates[candidate_count++] = (GLLocalLightCandidate){i, score, true};
    }

    // Sort all gathered lights
    qsort(candidates, candidate_count, sizeof(GLLocalLightCandidate), OpenGL_CompareLocalLightCandidates);
    
    // Apply light budget
    uint32_t selected_count = candidate_count;
    uint32_t budget = internal->state.settings.max_active_local_lights;
    if (budget > 0 && selected_count > budget)
        selected_count = budget;
    
    uint32_t point_count = 0;
    uint32_t spot_count = 0;
    for (uint32_t i = 0; i < selected_count; i++)
    {
        const GLLocalLightCandidate* candidate = &candidates[i];
        if (candidate->is_spot)
            selected_spots[spot_count++] = internal->state.spot_lights[candidate->source_index];
        else
            selected_points[point_count++] = internal->state.point_lights[candidate->source_index];
    }

    if (point_count > 0)
        memcpy(internal->state.point_lights, selected_points, point_count * sizeof(PointLightData));
    if (spot_count > 0)
        memcpy(internal->state.spot_lights, selected_spots, spot_count * sizeof(SpotLightData));

    internal->state.point_light_count = point_count;
    internal->state.spot_light_count = spot_count;
    
    if (internal->stats.frame_active)
    {
        internal->stats.current.local_lights_considered += considered_count;
        internal->stats.current.active_point_lights += point_count;
        internal->stats.current.active_spot_lights += spot_count;
        internal->stats.current.dropped_local_lights += considered_count - selected_count;
    }
}





// Returns the GLMaterial based on a handle
static const GLMaterial* OpenGL_GetMaterial(OpenGL_Backend* internal, MaterialHandle handle)
{
    if (handle.id == 0 || handle.id >= MAX_RESOURCES)
        return NULL;

    GLMaterial* mat = &internal->material_pool[handle.id];
    return mat->active ? mat : NULL;
}





// Returns a shader handle for a specific material
static ShaderHandle OpenGL_MaterialShader(OpenGL_Backend* internal, MaterialHandle handle)
{
    const GLMaterial* mat = OpenGL_GetMaterial(internal, handle);
    if (mat)
        return mat->shader;

    return (ShaderHandle){0};
}





// Returns whether a texture handle is valid
static bool OpenGL_TextureValid(OpenGL_Backend* internal, TextureHandle handle)
{
    return handle.id != 0 && handle.id < MAX_RESOURCES && internal->texture_pool[handle.id].active && internal->texture_pool[handle.id].id != 0;
}





// Returns the ID of an OpenGL environment map
static uint32_t OpenGL_EnvSkyboxTextureId(OpenGL_Backend* internal, EnvironmentMapHandle handle)
{
    GLEnvironmentMap* env = OpenGL_GetEnvMap(internal, handle);
    return env ? env->skybox.id : 0;
}






// Applies a material
static void OpenGL_ApplyMaterial(OpenGL_Backend* internal, GLuint program, MaterialHandle handle, Color instance_color, bool gbuffer_tint, bool bind_material_state)
{
    if (bind_material_state)
    {
        const GLMaterial* mat = OpenGL_GetMaterial(internal, handle);
        TextureHandle albedo = {0};
        TextureHandle normal = {0};
        TextureHandle metallic = {0};
        TextureHandle roughness = {0};
        TextureHandle ao = {0};
        float metallic_factor = 0.0f;
        float roughness_factor = 0.5f;
        
        if (mat)
        {
            albedo = mat->albedo;
            normal = mat->normal;
            metallic = mat->metallic;
            roughness = mat->roughness;
            ao = mat->ao;
            metallic_factor = mat->properties.metallic_factor;
            roughness_factor = mat->properties.roughness_factor;
        }

        glActiveTexture(GL_TEXTURE0);
        bool valid_albedo = OpenGL_TextureValid(internal, albedo);
        glBindTexture(GL_TEXTURE_2D, valid_albedo ? internal->texture_pool[albedo.id].id : internal->texture_pool[1].id);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, program, "u_Material.albedoMap"), 0);
        if (!gbuffer_tint)
            glUniform1i(OpenGL_GetCachedUniformLocation(internal, program, "u_Material.diffuse"), 0);

        bool valid_normal = OpenGL_TextureValid(internal, normal);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, program, "u_Material.hasNormalMap"), valid_normal ? 1 : 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, valid_normal ? internal->texture_pool[normal.id].id : internal->texture_pool[2].id);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, program, "u_Material.normalMap"), 1);

        bool valid_metallic = OpenGL_TextureValid(internal, metallic);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, program, "u_Material.hasMetallicMap"), valid_metallic ? 1 : 0);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, valid_metallic ? internal->texture_pool[metallic.id].id : internal->texture_pool[3].id);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, program, "u_Material.metallicMap"), 2);

        bool valid_roughness = OpenGL_TextureValid(internal, roughness);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, program, "u_Material.hasRoughnessMap"), valid_roughness ? 1 : 0);
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, valid_roughness ? internal->texture_pool[roughness.id].id : internal->texture_pool[1].id);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, program, "u_Material.roughnessMap"), 3);

        bool valid_ao = OpenGL_TextureValid(internal, ao);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, program, "u_Material.hasAOMap"), valid_ao ? 1 : 0);
        glActiveTexture(GL_TEXTURE4);
        glBindTexture(GL_TEXTURE_2D, valid_ao ? internal->texture_pool[ao.id].id : internal->texture_pool[1].id);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, program, "u_Material.aoMap"), 4);


        glUniform1f(OpenGL_GetCachedUniformLocation(internal, program, "u_Material.metallicFactor"), metallic_factor);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, program, "u_Material.roughnessFactor"), roughness_factor);
    }


    const char* tint_name = gbuffer_tint ? "u_Material.albedoTint" : "u_Material.tint";
    glUniform3fv(OpenGL_GetCachedUniformLocation(internal, program, tint_name), 1, (float*)&instance_color);

    // Kept separate from the vec3 tint so custom forward shaders without it keep working
    if (!gbuffer_tint)
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, program, "u_Material.tintAlpha"), instance_color.a);
}










// Binds the SSAO result (or a white fallback when SSAO is disabled).
void OpenGL_BindSSAOTexture(OpenGL_Backend* internal, GLuint program)
{
    GLint ssao_loc = OpenGL_GetCachedUniformLocation(internal, program, "ssaoMap");
    if (ssao_loc == -1)
        return;

    glUniform1i(ssao_loc, 5);
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_2D, internal->state.settings.enable_ssao ? internal->ssao.ssaoColorBufferBlur : internal->ssao.fallbackWhiteTexture);
}










// Applies cascade matrices computed by the shared helper into backend render state.
static void OpenGL_ApplyCascadeResult(RenderState* state, const ShadowCascadeResult* result)
{
    state->shadow_cascade_count = result->cascade_count;
   
    if (state->shadow_cascade_count < 1)
        state->shadow_cascade_count = 1;
    
    if (state->shadow_cascade_count > MAX_SHADOW_CASCADES)
        state->shadow_cascade_count = MAX_SHADOW_CASCADES;

    for (uint32_t i = 0; i < state->shadow_cascade_count; i++)
    {
        state->light_space_matrices[i] = result->light_space_matrices[i];
        state->shadow_texel_world_sizes[i] = result->shadow_texel_world_sizes[i];
    }

    for (uint32_t i = 1; i < state->shadow_cascade_count; i++)
        state->cascade_splits[i - 1] = result->cascade_splits[i - 1];

    state->cascade_blend_fraction = result->cascade_blend_fraction;
}










// Uploads cascaded shadow-map uniforms to a lit shader program.
void OpenGL_UploadShadowUniforms(OpenGL_Backend* internal, GLuint program, const RenderState* state)
{
    bool shadows_enabled = state->settings.enable_shadows;
    GLint loc = OpenGL_GetCachedUniformLocation(internal, program, "u_LightSpaceMatrices");
    if (loc != -1)
    {
        Matrix4 gl_matrices[MAX_SHADOW_CASCADES];
        for (uint32_t i = 0; i < state->shadow_cascade_count; i++)
            gl_matrices[i] = OpenGL_ProjectionToGL(state->light_space_matrices[i]);
        glUniformMatrix4fv(loc, (GLsizei)state->shadow_cascade_count, GL_FALSE, (float*)gl_matrices);
    }

    loc = OpenGL_GetCachedUniformLocation(internal, program, "u_ShadowCascadeCount");
    if (loc != -1)
        glUniform1i(loc, shadows_enabled ? (GLint)state->shadow_cascade_count : 0);

    loc = OpenGL_GetCachedUniformLocation(internal, program, "u_ShadowTexelSizes");
    if (loc != -1)
        glUniform1fv(loc, (GLsizei)state->shadow_cascade_count, state->shadow_texel_world_sizes);

    if (state->shadow_cascade_count > 1)
    {
        loc = OpenGL_GetCachedUniformLocation(internal, program, "u_CascadeSplits");
        if (loc != -1)
            glUniform1fv(loc, (GLsizei)(state->shadow_cascade_count - 1), state->cascade_splits);
        
        loc = OpenGL_GetCachedUniformLocation(internal, program, "u_ShadowCameraNear");
        if (loc != -1)
            glUniform1f(loc, state->shadow_camera_near);

        loc = OpenGL_GetCachedUniformLocation(internal, program, "u_CascadeBlendFraction");
        if (loc != -1)
            glUniform1f(loc, state->cascade_blend_fraction);
    }

    loc = OpenGL_GetCachedUniformLocation(internal, program, "u_CameraForward");
    if (loc != -1)
        glUniform3fv(loc, 1, (float*)&state->camera_forward);

    loc = OpenGL_GetCachedUniformLocation(internal, program, "u_ShadowMaxDistance");
    if (loc != -1)
    {
        // If there are no directional lights, fallback to a safe 200.0f units
        float max_dist = (state->dir_light_count > 0) ? state->dir_lights[0].shadow_max_distance : 200.0f;
        glUniform1f(loc, max_dist);
    }
}










// Uploads standardized FrameBlock UBO (slot 0) from current render state
static void OpenGL_UploadFrameUBO(OpenGL_Backend* internal, uint32_t width, uint32_t height)
{
    const RenderState* s = &internal->state;
    GLSL_FrameBlock frame_block = {
        .view = s->view_matrix,
        .projection = OpenGL_ProjectionToGL(s->projection_matrix),
        .view_pos_gamma = { s->camera_pos.x, s->camera_pos.y, s->camera_pos.z, s->settings.gamma },
        .screen_tone = {
            (float)width,
            (float)height,
            s->settings.exposure > 0.001f ? s->settings.exposure : 1.0f,
            s->settings.enable_ssao ? 1.0f : 0.0f
        },
        .ambient = { s->global_ambient_color.r, s->global_ambient_color.g, s->global_ambient_color.b, s->global_ambient_illumination },
        .debug_params = { 0, 0, 0, 0 }
    };
    OpenGL_UploadUBO(internal, OPENGL_UBO_FRAME, &frame_block, sizeof(frame_block));
}





// Uploads standardized SkinBlock UBO (slot 4) with identity fallback for static draws
static void OpenGL_UploadSkinUBO(OpenGL_Backend* internal, const Matrix4* bone_matrices, bool is_skinned)
{
    if (bone_matrices && is_skinned)
    {
        OpenGL_UploadUBO(internal, OPENGL_UBO_SKIN, bone_matrices, sizeof(Matrix4) * MAX_BONES);
        return;
    }

    static Matrix4 identity_bones[MAX_BONES];
    static bool initialized = false;

    if (!initialized)
    {
        for (int b = 0; b < MAX_BONES; b++)
            identity_bones[b] = Matrix4Identity();
        initialized = true;
    }
    
    OpenGL_UploadUBO(internal, OPENGL_UBO_SKIN, identity_bones, sizeof(identity_bones));
}






// Uploads MaterialBlock UBO (slot 2) and binds material textures to standardized slots 0..4
static void OpenGL_ApplyGBufferMaterial(OpenGL_Backend* internal, MaterialHandle handle, Color instance_color, bool bind_textures)
{
    const GLMaterial* mat = OpenGL_GetMaterial(internal, handle);
    TextureHandle albedo = {0};
    TextureHandle normal = {0};
    TextureHandle metallic = {0};
    TextureHandle roughness = {0};
    TextureHandle ao = {0};
    float metallic_factor = 0.0f;
    float roughness_factor = 0.5f;

    if (mat)
    {
        albedo = mat->albedo;
        normal = mat->normal;
        metallic = mat->metallic;
        roughness = mat->roughness;
        ao = mat->ao;
        metallic_factor = mat->properties.metallic_factor;
        roughness_factor = mat->properties.roughness_factor;
    }

    bool valid_normal = OpenGL_TextureValid(internal, normal);
    bool valid_metallic = OpenGL_TextureValid(internal, metallic);
    bool valid_roughness = OpenGL_TextureValid(internal, roughness);
    bool valid_ao = OpenGL_TextureValid(internal, ao);

    if (bind_textures)
    {
        bool valid_albedo = OpenGL_TextureValid(internal, albedo);
        glActiveTexture(GL_TEXTURE0 + OPENGL_TEX_SLOT_ALBEDO);
        glBindTexture(GL_TEXTURE_2D, valid_albedo ? internal->texture_pool[albedo.id].id : internal->texture_pool[1].id);
        glActiveTexture(GL_TEXTURE0 + OPENGL_TEX_SLOT_NORMAL);
        glBindTexture(GL_TEXTURE_2D, valid_normal ? internal->texture_pool[normal.id].id : internal->texture_pool[2].id);
        glActiveTexture(GL_TEXTURE0 + OPENGL_TEX_SLOT_METALLIC);
        glBindTexture(GL_TEXTURE_2D, valid_metallic ? internal->texture_pool[metallic.id].id : internal->texture_pool[3].id);
        glActiveTexture(GL_TEXTURE0 + OPENGL_TEX_SLOT_ROUGHNESS);
        glBindTexture(GL_TEXTURE_2D, valid_roughness ? internal->texture_pool[roughness.id].id : internal->texture_pool[1].id);
        glActiveTexture(GL_TEXTURE0 + OPENGL_TEX_SLOT_AO);
        glBindTexture(GL_TEXTURE_2D, valid_ao ? internal->texture_pool[ao.id].id : internal->texture_pool[1].id);
    }

    GLSL_MaterialBlock mat_block = {
        .albedo_tint = { instance_color.r, instance_color.g, instance_color.b, instance_color.a },
        .factors = { metallic_factor, roughness_factor, 0.0f, 0.0f },
        .tex_flags = { valid_normal ? 1 : 0, valid_metallic ? 1 : 0, valid_roughness ? 1 : 0, valid_ao ? 1 : 0 }
    };

    OpenGL_UploadUBO(internal, OPENGL_UBO_MATERIAL, &mat_block, sizeof(mat_block));
}





// Draws the queued shadow casters with a specific light-space matrix.
void OpenGL_DrawShadowQueue(OpenGL_Backend* internal, const Matrix4* light_space_matrix)
{
    uint32_t current_shader = 0;
    uint32_t current_mesh = UINT32_MAX;
    Frustum light_frustum = Frustum_ExtractFromMatrix(*light_space_matrix);
    Matrix4 gl_light_space = OpenGL_ProjectionToGL(*light_space_matrix);

    for (uint32_t i = 0; i < internal->command_count; i++)
    {
        RenderItem* cmd = &internal->command_queue[i];

        if (cmd->mesh.id == 0 || cmd->mesh.id >= MAX_RESOURCES || !internal->mesh_pool[cmd->mesh.id].active)
            continue;

        if ((cmd->flags & RENDER_ITEM_CAST_SHADOWS) == 0)
            continue;

        if (!OpenGL_ItemInFrustum(cmd, &light_frustum))
            continue;

        GLMesh* gl_mesh = &internal->mesh_pool[cmd->mesh.id];
        bool is_skinned = cmd->bone_matrices != NULL && gl_mesh->is_skinned;

        // Dynamically select the internal shadow shader based on skeleton presence and skinned mesh format
        ShaderHandle target_shader = is_skinned ? internal->shadow.skinned_shader : internal->shadow.static_shader;
        GLShader* gl_shader = &internal->shader_pool[target_shader.id];

        if (current_shader != target_shader.id)
        {
            glUseProgram(gl_shader->program);
            current_shader = target_shader.id;
        }

        GLSL_DrawBlock draw_block = {
            .model = cmd->transform,
            .light_space_matrix = gl_light_space,
            .flags = { 0.0f, 0.0f, 0.0f, 0.0f }
        };
        OpenGL_UploadUBO(internal, OPENGL_UBO_DRAW, &draw_block, sizeof(draw_block));

        if (is_skinned)
            OpenGL_UploadSkinUBO(internal, cmd->bone_matrices, true);

        if (current_mesh != cmd->mesh.id)
        {
            glBindVertexArray(gl_mesh->vao);
            current_mesh = cmd->mesh.id;
        }

        OpenGL_TrackedDrawElements(internal, GL_TRIANGLES, gl_mesh->index_count, GL_UNSIGNED_INT, 0);
    }
}










// Fills directional, spot, and point shadow maps from the current item queue
void OpenGL_ExecuteShadowPass(OpenGL_Backend* internal)
{
    if (!internal->state.settings.enable_shadows)
        return;

    bool any_dir_shadows = false;
    if (internal->state.dir_light_count > 0 && internal->state.dir_lights[0].casts_shadows)
        any_dir_shadows = true;

    bool any_spot_shadows = false;
    for (uint32_t i = 0; i < internal->state.spot_light_count && !any_spot_shadows; i++)
    {
        if (internal->state.spot_lights[i].casts_shadows)
            any_spot_shadows = true;
    }

    bool any_point_shadows = false;
    for (uint32_t i = 0; i < internal->state.point_light_count && !any_point_shadows; i++)
    {
        if (internal->state.point_lights[i].casts_shadows)
            any_point_shadows = true;
    }

    if (!any_dir_shadows && !any_spot_shadows && !any_point_shadows)
        return;

    if (any_dir_shadows)
    {
        ShadowCascadeCamera cascade_camera = {0};
        cascade_camera.position = internal->state.shadow_camera_pos;
        cascade_camera.forward = internal->state.camera_forward;
        cascade_camera.right = internal->state.camera_right;
        cascade_camera.up = internal->state.camera_up;
        cascade_camera.near_z = internal->state.shadow_camera_near;
        cascade_camera.far_z = internal->state.shadow_camera_far;
        cascade_camera.fov = internal->state.shadow_camera_fov;
        cascade_camera.aspect = internal->state.shadow_camera_aspect;
        ShadowCascadeResult cascade_result;
        Render_ComputeDirectionalCascades(&internal->state.dir_lights[0], &cascade_camera, internal->state.settings.shadow_map_resolution, &cascade_result);
        OpenGL_ApplyCascadeResult(&internal->state, &cascade_result);
    }

    glDisable(GL_CULL_FACE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.0f, 1.0f);

    // --- Directional Light Cascades ---
    if (any_dir_shadows)
    {
        OpenGL_StatsBeginPass(internal, RENDER_TIMED_PASS_DIRECTIONAL_SHADOWS);
        uint32_t cascade_count = internal->state.shadow_cascade_count;
        if (cascade_count < 1)
            cascade_count = 1;

        glBindFramebuffer(GL_FRAMEBUFFER, internal->shadow.depthMapFBO);
        uint32_t shadow_res = SHADOW_WIDTH;
        if (internal->state.settings.shadow_map_resolution > 0)
            shadow_res = internal->state.settings.shadow_map_resolution;
        
        for (uint32_t c = 0; c < cascade_count; c++)
        {
            glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, internal->shadow.depthMapTextureArray, 0, c);
            glViewport(0, 0, shadow_res, shadow_res);
            glClear(GL_DEPTH_BUFFER_BIT);
            OpenGL_DrawShadowQueue(internal, &internal->state.light_space_matrices[c]);
        }

        OpenGL_StatsEndPass(internal);
    }


    
    // --- SpotLight Shadows ---

    if (any_spot_shadows)
    {
        OpenGL_StatsBeginPass(internal, RENDER_TIMED_PASS_SPOT_SHADOWS);
        glBindFramebuffer(GL_FRAMEBUFFER, internal->shadow.spotDepthMapFBO);

        // We only process up to the max limit for shadow-casting spotlights
        int shadow_spot_index = 0;

        for (uint32_t i = 0; i < internal->state.spot_light_count; i++)
        {
            if (shadow_spot_index >= MAX_SHADOW_CASTING_SPOTLIGHTS)
                break; // Hard cap

            SpotLightData* sl = &internal->state.spot_lights[i];

            if (!sl->casts_shadows)
                continue;

            // Make the Perspective Projection for the Spotlight. We use the outer_cut_off (in degrees) * 2 to get the full FOV of the cone
            float fov_rad = acosf(sl->outer_cut_off) * 2.0f;
            Matrix4 spotProj = Matrix4Perspective(fov_rad, 1.0f, 0.1f, 100.0f); // Adjust 100.0f to max distance - TODO: investigate this

            // Create the View Matrix
            Vector3 target = {
                sl->position.x + sl->direction.x,
                sl->position.y + sl->direction.y,
                sl->position.z + sl->direction.z
            };
            
            // If the light points straight down, use a different UP vector to prevent matrix singularity.
            Vector3 up = {0.0f, 1.0f, 0.0f};
            if (fabsf(sl->direction.y) > 0.99f)
                up = (Vector3){0.0f, 0.0f, 1.0f};
            
            Matrix4 spotView = Matrix4LookAt(sl->position, target, up);
            
            // Save the matrix so we can pass it to the deferred shader later
            internal->state.spot_light_matrices[shadow_spot_index] = Matrix4Multiply(spotProj, spotView);
            
            // Render to the specific layer of the Texture Array
            glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, internal->shadow.spotDepthMapTextureArray, 0, shadow_spot_index);
            glViewport(0, 0, 1024, 1024);
            glClear(GL_DEPTH_BUFFER_BIT);
            
            OpenGL_DrawShadowQueue(internal, &internal->state.spot_light_matrices[shadow_spot_index]);
            
            shadow_spot_index++;
        }

        OpenGL_StatsEndPass(internal);
    }



    // --- Point Light Shadows ---

    if (any_point_shadows)
    {
        OpenGL_StatsBeginPass(internal, RENDER_TIMED_PASS_POINT_SHADOWS);
        glBindFramebuffer(GL_FRAMEBUFFER, internal->shadow.pointDepthMapFBO);
        glViewport(0, 0, 1024, 1024);

        int shadow_point_index = 0;
        uint32_t current_point_shader = 0;
        uint32_t current_point_mesh = UINT32_MAX;

        for (uint32_t i = 0; i < internal->state.point_light_count; i++)
        {
            if (shadow_point_index >= MAX_SHADOW_CASTING_POINT_LIGHTS)
                break;

            PointLightData* pl = &internal->state.point_lights[i];

            if (!pl->casts_shadows)
                continue;

            // Matrices and light position change for every point light.
            current_point_shader = 0;
            current_point_mesh = UINT32_MAX;

            // 90 Degree FOV forms a perfect box. Aspect ratio is 1.0f.
            float fov_rad = 90.0f * (3.14159265359f / 180.0f);
            Matrix4 shadowProj = OpenGL_ProjectionToGL(Matrix4Perspective(fov_rad, 1.0f, 0.1f, 100.0f)); // Adjust 100.0f to max distance
            Vector3 pos = pl->position;

            // The 6 directions of a Cubemap (Right, Left, Top, Bottom, Near, Far)
            Matrix4 shadowTransforms[6];
            shadowTransforms[0] = Matrix4Multiply(shadowProj, Matrix4LookAt(pos, (Vector3){pos.x + 1.0f, pos.y, pos.z}, (Vector3){0.0f, -1.0f, 0.0f}));
            shadowTransforms[1] = Matrix4Multiply(shadowProj, Matrix4LookAt(pos, (Vector3){pos.x - 1.0f, pos.y, pos.z}, (Vector3){0.0f, -1.0f, 0.0f}));
            shadowTransforms[2] = Matrix4Multiply(shadowProj, Matrix4LookAt(pos, (Vector3){pos.x, pos.y + 1.0f, pos.z}, (Vector3){0.0f,  0.0f,  1.0f}));
            shadowTransforms[3] = Matrix4Multiply(shadowProj, Matrix4LookAt(pos, (Vector3){pos.x, pos.y - 1.0f, pos.z}, (Vector3){0.0f,  0.0f, -1.0f}));
            shadowTransforms[4] = Matrix4Multiply(shadowProj, Matrix4LookAt(pos, (Vector3){pos.x, pos.y, pos.z + 1.0f}, (Vector3){0.0f, -1.0f, 0.0f}));
            shadowTransforms[5] = Matrix4Multiply(shadowProj, Matrix4LookAt(pos, (Vector3){pos.x, pos.y, pos.z - 1.0f}, (Vector3){0.0f, -1.0f, 0.0f}));

            float light_radius = OpenGL_LocalLightRadius(pl->color, pl->intensity, pl->constant, pl->linear, pl->quadratic);

            GLSL_PointShadowPassBlock pt_pass = {
                .light_pos_far = { pos.x, pos.y, pos.z, 100.0f }
            };
            OpenGL_UploadUBO(internal, OPENGL_UBO_PASS, &pt_pass, sizeof(pt_pass));


            // Render 6 standard depth passes
            for (int face = 0; face < 6; face++)
            {
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, internal->shadow.pointDepthMaps[shadow_point_index], 0);
                glClear(GL_DEPTH_BUFFER_BIT);

                for (uint32_t c = 0; c < internal->command_count; c++)
                {
                    RenderItem* cmd = &internal->command_queue[c];

                    if (cmd->mesh.id == 0 || cmd->mesh.id >= MAX_RESOURCES || !internal->mesh_pool[cmd->mesh.id].active)
                        continue;

                    if ((cmd->flags & RENDER_ITEM_CAST_SHADOWS) == 0)
                        continue;

                    // Extract Position from transform Matrix
                    Vector3 mesh_center = {
                        cmd->transform.m03,
                        cmd->transform.m13,
                        cmd->transform.m23
                    };

                    float scale_x = sqrtf(cmd->transform.m00*cmd->transform.m00 + cmd->transform.m10*cmd->transform.m10 + cmd->transform.m20*cmd->transform.m20);
                    float scale_y = sqrtf(cmd->transform.m01*cmd->transform.m01 + cmd->transform.m11*cmd->transform.m11 + cmd->transform.m21*cmd->transform.m21);
                    float scale_z = sqrtf(cmd->transform.m02*cmd->transform.m02 + cmd->transform.m12*cmd->transform.m12 + cmd->transform.m22*cmd->transform.m22);
                    float max_scale = fmaxf(scale_x, fmaxf(scale_y, scale_z));

                    // Calculate final world-space radius
                    float world_bounding_radius = internal->mesh_pool[cmd->mesh.id].bounding_radius * max_scale;

                    // Calculate Distance
                    float dx = mesh_center.x - pos.x;
                    float dy = mesh_center.y - pos.y;
                    float dz = mesh_center.z - pos.z;
                    float dist = sqrtf(dx*dx + dy*dy + dz*dz);
                    if (dist > (light_radius + world_bounding_radius))
                        continue;

                    bool is_skinned = cmd->bone_matrices != NULL && internal->mesh_pool[cmd->mesh.id].is_skinned;
                    ShaderHandle target_shader = is_skinned ? internal->shadow.point_skinned_shader : internal->shadow.point_static_shader;

                    if (current_point_shader != target_shader.id)
                    {
                        glUseProgram(internal->shader_pool[target_shader.id].program);
                        current_point_shader = target_shader.id;
                    }

                    GLSL_DrawBlock draw_block = {
                        .model = cmd->transform,
                        .light_space_matrix = shadowTransforms[face],
                        .flags = { 0.0f, 0.0f, 0.0f, 0.0f }
                    };
                    OpenGL_UploadUBO(internal, OPENGL_UBO_DRAW, &draw_block, sizeof(draw_block));


                    if (is_skinned)
                        OpenGL_UploadSkinUBO(internal, cmd->bone_matrices, true);

                    if (current_point_mesh != cmd->mesh.id)
                    {
                        glBindVertexArray(internal->mesh_pool[cmd->mesh.id].vao);
                        current_point_mesh = cmd->mesh.id;
                    }

                    OpenGL_TrackedDrawElements(internal, GL_TRIANGLES, internal->mesh_pool[cmd->mesh.id].index_count, GL_UNSIGNED_INT, 0);
                }
            }

            shadow_point_index++;
        }
    }


    glDisable(GL_POLYGON_OFFSET_FILL);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);

    glViewport(0, 0, internal->state.window_width, internal->state.window_height);
}















// Binds the current output framebuffer (the window or a render target) for forward rendering.
void OpenGL_BindOutputFramebuffer(OpenGL_Backend* internal)
{
    GLuint fbo = internal->state.output_fbo;
    GLenum buffer = fbo != 0 ? GL_COLOR_ATTACHMENT0 : GL_BACK;

    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glDrawBuffer(buffer);
    glReadBuffer(buffer);
}










// Uploads generic renderer uniforms
void OpenGL_UploadCommonUniforms(OpenGL_Backend* internal, GLuint program, const RenderState* state)
{
    GLint gamma_loc = OpenGL_GetCachedUniformLocation(internal, program, "u_Gamma");
    if (gamma_loc != -1)
        glUniform1f(gamma_loc, state->settings.gamma > 0.01f ? state->settings.gamma : 2.2f);

    GLint exp_loc = OpenGL_GetCachedUniformLocation(internal, program, "u_Exposure");
    if (exp_loc != -1)
        glUniform1f(exp_loc, state->settings.exposure > 0.001f ? state->settings.exposure : 1.0f);

    GLint ambient_color_loc = OpenGL_GetCachedUniformLocation(internal, program, "u_GlobalAmbientColor");
    if (ambient_color_loc != -1)
        glUniform3fv(ambient_color_loc, 1, (float*)&state->global_ambient_color);

    GLint ambient_int_loc = OpenGL_GetCachedUniformLocation(internal, program, "u_GlobalAmbientIllumination");
    if (ambient_int_loc != -1)
        glUniform1f(ambient_int_loc, state->global_ambient_illumination);
}










// Extracts the string formatting for lights
void OpenGL_UploadLightUniforms(OpenGL_Backend* internal, GLuint program, const RenderState* state)
{
    OpenGL_UploadCommonUniforms(internal, program, state);
    char uniform_name[64];
    bool shadows_enabled = state->settings.enable_shadows;

    // --- Upload Directional Lights ---
    glUniform1i(OpenGL_GetCachedUniformLocation(internal, program, "u_DirLightCount"), state->dir_light_count);
    for (uint32_t j = 0; j < state->dir_light_count; j++)
    {
        const DirectionalLightData* dl = &state->dir_lights[j];
        sprintf(uniform_name, "u_DirLights[%d].direction", j);
        glUniform3fv(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), 1, (float*)&dl->direction);
        sprintf(uniform_name, "u_DirLights[%d].color", j);
        glUniform3fv(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), 1, (float*)&dl->color);
        sprintf(uniform_name, "u_DirLights[%d].intensity", j);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), dl->intensity);
        sprintf(uniform_name, "u_DirLights[%d].ambientStrength", j); 
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), dl->ambient_strength);
        sprintf(uniform_name, "u_DirLights[%d].castsShadows", j);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), (shadows_enabled && dl->casts_shadows) ? 1 : 0);
    }


    // --- Upload Point Lights ---
    uint32_t forward_point_count = state->point_light_count;
    if (forward_point_count > OPENGL_FORWARD_MAX_POINT_LIGHTS)
        forward_point_count = OPENGL_FORWARD_MAX_POINT_LIGHTS;

    glUniform1i(OpenGL_GetCachedUniformLocation(internal, program, "u_PointLightCount"), forward_point_count);

    for (uint32_t j = 0; j < forward_point_count; j++)
    {
        const PointLightData* pl = &state->point_lights[j];
        sprintf(uniform_name, "u_PointLights[%d].position", j);
        glUniform3fv(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), 1, (float*)&pl->position);
        sprintf(uniform_name, "u_PointLights[%d].color", j);
        glUniform3fv(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), 1, (float*)&pl->color);
        sprintf(uniform_name, "u_PointLights[%d].intensity", j);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), pl->intensity);
        sprintf(uniform_name, "u_PointLights[%d].constant", j);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), pl->constant);
        sprintf(uniform_name, "u_PointLights[%d].linear", j);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), pl->linear);
        sprintf(uniform_name, "u_PointLights[%d].quadratic", j);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), pl->quadratic);
        sprintf(uniform_name, "u_PointLights[%d].castsShadows", j);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), (shadows_enabled && pl->casts_shadows) ? 1 : 0);
    }


    // --- Upload Spot Lights ---
    uint32_t forward_spot_count = state->spot_light_count;
    if (forward_spot_count > OPENGL_FORWARD_MAX_SPOT_LIGHTS)
        forward_spot_count = OPENGL_FORWARD_MAX_SPOT_LIGHTS;

    glUniform1i(OpenGL_GetCachedUniformLocation(internal, program, "u_SpotLightCount"), forward_spot_count);
    
    for (uint32_t j = 0; j < forward_spot_count; j++)
    {
        const SpotLightData* sl = &state->spot_lights[j];
        sprintf(uniform_name, "u_SpotLights[%d].position", j);
        glUniform3fv(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), 1, (float*)&sl->position);
        sprintf(uniform_name, "u_SpotLights[%d].direction", j);
        glUniform3fv(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), 1, (float*)&sl->direction);
        sprintf(uniform_name, "u_SpotLights[%d].color", j);
        glUniform3fv(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), 1, (float*)&sl->color);
        sprintf(uniform_name, "u_SpotLights[%d].intensity", j);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), sl->intensity);
        sprintf(uniform_name, "u_SpotLights[%d].constant", j);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), sl->constant);
        sprintf(uniform_name, "u_SpotLights[%d].linear", j);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), sl->linear);
        sprintf(uniform_name, "u_SpotLights[%d].quadratic", j);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), sl->quadratic);
        sprintf(uniform_name, "u_SpotLights[%d].cutOff", j);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), sl->inner_cut_off);
        sprintf(uniform_name, "u_SpotLights[%d].outerCutOff", j);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), sl->outer_cut_off);
        sprintf(uniform_name, "u_SpotLights[%d].castsShadows", j);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), (shadows_enabled && sl->casts_shadows) ? 1 : 0);
    }
}










// Uploads only directional light uniforms
void OpenGL_UploadDirectionalLightUniforms(OpenGL_Backend* internal, GLuint program, const RenderState* state)
{
    char uniform_name[64];
    bool shadows_enabled = state->settings.enable_shadows;

    // --- Upload Directional Lights ---
    glUniform1i(OpenGL_GetCachedUniformLocation(internal, program, "u_DirLightCount"), state->dir_light_count);
    for (uint32_t j = 0; j < state->dir_light_count; j++)
    {
        const DirectionalLightData* dl = &state->dir_lights[j];
        sprintf(uniform_name, "u_DirLights[%d].direction", j);
        glUniform3fv(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), 1, (float*)&dl->direction);
        sprintf(uniform_name, "u_DirLights[%d].color", j);
        glUniform3fv(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), 1, (float*)&dl->color);
        sprintf(uniform_name, "u_DirLights[%d].intensity", j);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), dl->intensity);
        sprintf(uniform_name, "u_DirLights[%d].ambientStrength", j); 
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), dl->ambient_strength);
        sprintf(uniform_name, "u_DirLights[%d].castsShadows", j);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, program, uniform_name), (shadows_enabled && dl->casts_shadows) ? 1 : 0);
    }
}










// Executes the geometry pre-pass for SSAO
void ExecuteGBufferPass(OpenGL_Backend* internal, uint32_t opaque_count)
{
    glViewport(0, 0, internal->state.render_width, internal->state.render_height);
    glBindFramebuffer(GL_FRAMEBUFFER, internal->ssao.gBufferFBO);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // If wireframe setting is enabled, render in wireframe mode
    if (internal->state.settings.wireframe_mode)
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);

    uint32_t current_g_shader = 0;
    uint32_t current_material = UINT32_MAX;
    uint32_t current_mesh = UINT32_MAX;
    Frustum camera_frustum = OpenGL_ExtractViewFrustum(&internal->state);

    OpenGL_UploadFrameUBO(internal, internal->state.render_width, internal->state.render_height);

    for (uint32_t i = 0; i < opaque_count; i++)
    {
        RenderItem* cmd = &internal->command_queue[i];
        if (!internal->mesh_pool[cmd->mesh.id].active)
            continue;

        if (!OpenGL_ItemInFrustum(cmd, &camera_frustum))
        {
            if (internal->stats.frame_active)
                internal->stats.current.frustum_culled_items++;

            continue;
        }

        bool is_skinned = cmd->bone_matrices != NULL && internal->mesh_pool[cmd->mesh.id].is_skinned;
        ShaderHandle target_g_handle = is_skinned ? internal->ssao.g_buffer_skinned_shader : internal->ssao.g_buffer_shader;
        GLShader* g_prog = &internal->shader_pool[target_g_handle.id];

        if (current_g_shader != target_g_handle.id)
        {
            glUseProgram(g_prog->program);
            current_g_shader = target_g_handle.id;
            current_material = UINT32_MAX;
        }


        bool material_changed = current_material != cmd->material.id;
        OpenGL_ApplyGBufferMaterial(internal, cmd->material, cmd->color, material_changed);
        current_material = cmd->material.id;

        GLSL_DrawBlock draw_block = {
            .model = cmd->transform,
            .light_space_matrix = Matrix4Identity(),
            .flags = { (cmd->flags & RENDER_ITEM_RECEIVE_SHADOWS) ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f }
        };
        OpenGL_UploadUBO(internal, OPENGL_UBO_DRAW, &draw_block, sizeof(draw_block));

        if (is_skinned)
            OpenGL_UploadSkinUBO(internal, cmd->bone_matrices, true);

        GLMesh* gl_mesh = &internal->mesh_pool[cmd->mesh.id];
        if (current_mesh != cmd->mesh.id)
        {
            glBindVertexArray(gl_mesh->vao);
            current_mesh = cmd->mesh.id;
        }

        OpenGL_TrackedDrawElements(internal, GL_TRIANGLES, gl_mesh->index_count, GL_UNSIGNED_INT, 0);
    }

    if (internal->state.settings.wireframe_mode)
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
}










// Executes deferred lighting pass
void ExecuteDeferredLightingPass(OpenGL_Backend* internal)
{
    // If lighting is disabled, skip lighting pass
    if (!internal->state.settings.enable_lighting)
    {
        OpenGL_BindOutputFramebuffer(internal);
        glViewport(0, 0, internal->state.window_width, internal->state.window_height);
        GLuint post_prog = internal->shader_pool[internal->deferred.post_shader.id].program;
        glUseProgram(post_prog);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, internal->ssao.gAlbedoSpec);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, post_prog, "hdrLightingMap"), 0);
        OpenGL_UploadCommonUniforms(internal, post_prog, &internal->state);
        glBindVertexArray(internal->quad_vao);
        OpenGL_TrackedDrawArrays(internal, GL_TRIANGLES, 0, 6);
        return;
    }


    // Accumulate every light in linear HDR space. Tone mapping and gamma must happen once, after additive blending
    glViewport(0, 0, internal->state.render_width, internal->state.render_height);
    glBindFramebuffer(GL_FRAMEBUFFER, internal->deferred.lighting_fbo);
    glDrawBuffer(GL_COLOR_ATTACHMENT0);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    // --- Global pass ---

    GLuint def_prog = internal->shader_pool[internal->deferred.deferred_shader.id].program;
    glUseProgram(def_prog);

    // Bind G-Buffer Textures
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, internal->ssao.gPosition); glUniform1i(OpenGL_GetCachedUniformLocation(internal, def_prog, "gPosition"), 0);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, internal->ssao.gNormal); glUniform1i(OpenGL_GetCachedUniformLocation(internal, def_prog, "gNormal"), 1);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, internal->ssao.gAlbedoSpec); glUniform1i(OpenGL_GetCachedUniformLocation(internal, def_prog, "gAlbedoSpec"), 2);
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, internal->state.settings.enable_ssao ? internal->ssao.ssaoColorBufferBlur : internal->ssao.fallbackWhiteTexture); glUniform1i(OpenGL_GetCachedUniformLocation(internal, def_prog, "ssaoMap"), 3);
    glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D_ARRAY, internal->shadow.depthMapTextureArray); glUniform1i(OpenGL_GetCachedUniformLocation(internal, def_prog, "shadowMap"), 4);

    GLEnvironmentMap* global_env = OpenGL_GetEnvMap(internal, internal->state.env_map);
    bool has_global_ibl = internal->state.has_env_map && global_env && global_env->has_ibl;

    // Bind IBL Maps
    glUniform1i(OpenGL_GetCachedUniformLocation(internal, def_prog, "u_HasIBL"), has_global_ibl ? 1 : 0);
    const int ibl_debug_mode = 0; // Set to 1 for compressed RGB irradiance or 2 for logarithmic luminance.
    glUniform1i(OpenGL_GetCachedUniformLocation(internal, def_prog, "u_IBLDebugMode"), ibl_debug_mode);
    if (has_global_ibl)
    {
        glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_CUBE_MAP, OpenGL_TextureGL(internal, global_env->irradiance)); glUniform1i(OpenGL_GetCachedUniformLocation(internal, def_prog, "irradianceMap"), 5);
        glActiveTexture(GL_TEXTURE6); glBindTexture(GL_TEXTURE_CUBE_MAP, OpenGL_TextureGL(internal, global_env->prefilter)); glUniform1i(OpenGL_GetCachedUniformLocation(internal, def_prog, "prefilterMap"), 6);
        glActiveTexture(GL_TEXTURE7); glBindTexture(GL_TEXTURE_2D, OpenGL_TextureGL(internal, global_env->brdf_lut)); glUniform1i(OpenGL_GetCachedUniformLocation(internal, def_prog, "brdfLUT"), 7);
    }
    
    // Upload Uniforms
    glUniformMatrix4fv(OpenGL_GetCachedUniformLocation(internal, def_prog, "u_View"), 1, GL_FALSE, (float*)&internal->state.view_matrix);
    glUniform3fv(OpenGL_GetCachedUniformLocation(internal, def_prog, "u_ViewPos"), 1, (float*)&internal->state.camera_pos);
    glUniform1i(OpenGL_GetCachedUniformLocation(internal, def_prog, "u_EnableSSAO"), internal->state.settings.enable_ssao ? 1 : 0);
    OpenGL_UploadCommonUniforms(internal, def_prog, &internal->state);

    OpenGL_UploadShadowUniforms(internal, def_prog, &internal->state);

    OpenGL_UploadDirectionalLightUniforms(internal, def_prog, &internal->state);

    glDisable(GL_DEPTH_TEST);
    glBindVertexArray(internal->quad_vao);
    OpenGL_TrackedDrawArrays(internal, GL_TRIANGLES, 0, 6);


    // --- Local IBL probe replacement volumes ---
    if (internal->state.reflection_probe_count > 0 && internal->deferred.probe_volume_shader.id != 0)
    {
        GLuint probe_program = internal->shader_pool[internal->deferred.probe_volume_shader.id].program;
        glUseProgram(probe_program);

        glUniform1i(OpenGL_GetCachedUniformLocation(internal, probe_program, "gPosition"), 0);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, probe_program, "gNormal"), 1);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, probe_program, "gAlbedoSpec"), 2);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, probe_program, "ssaoMap"), 3);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, probe_program, "localIrradianceMap"), 4);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, probe_program, "localPrefilterMap"), 5);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, probe_program, "globalIrradianceMap"), 6);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, probe_program, "globalPrefilterMap"), 7);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, probe_program, "brdfLUT"), 8);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, probe_program, "u_IBLDebugMode"), ibl_debug_mode);

        glUniform3fv(OpenGL_GetCachedUniformLocation(internal, probe_program, "u_ViewPos"), 1, (float*)&internal->state.camera_pos);
        glUniform2f(OpenGL_GetCachedUniformLocation(internal, probe_program, "u_ScreenSize"), (float)internal->state.render_width, (float)internal->state.render_height);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, probe_program, "u_EnableSSAO"), internal->state.settings.enable_ssao ? 1 : 0);
        OpenGL_UploadCommonUniforms(internal, probe_program, &internal->state);

        bool has_global_ibl = internal->state.has_env_map && global_env && global_env->has_ibl;
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, probe_program, "u_HasGlobalIBL"), has_global_ibl ? 1 : 0);

        glActiveTexture(GL_TEXTURE6);
        glBindTexture(GL_TEXTURE_CUBE_MAP, has_global_ibl ? OpenGL_TextureGL(internal, global_env->irradiance) : 0);
        glActiveTexture(GL_TEXTURE7);
        glBindTexture(GL_TEXTURE_CUBE_MAP, has_global_ibl ? OpenGL_TextureGL(internal, global_env->prefilter) : 0);
        glActiveTexture(GL_TEXTURE8);
        glBindTexture(GL_TEXTURE_2D, has_global_ibl ? OpenGL_TextureGL(internal, global_env->brdf_lut) : 0);

        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glDisable(GL_CULL_FACE);
        glBindVertexArray(internal->quad_vao);

        for (uint32_t probe_index = 0; probe_index < internal->state.reflection_probe_count; probe_index++)
        {
            ReflectionProbeData* probe = &internal->state.reflection_probes[probe_index];
            GLReflectionProbe* captured = NULL;
            for (uint32_t slot_index = 0; slot_index < MAX_REFLECTION_PROBES; slot_index++)
            {
                GLReflectionProbe* candidate = &internal->reflection_probes[slot_index];
                if (candidate->active && candidate->entity_id == probe->entity_id)
                {
                    captured = candidate;
                    break;
                }
            }

            GLEnvironmentMap* captured_env = captured ? OpenGL_GetEnvMap(internal, captured->environment) : NULL;
            if (!captured_env || captured_env->irradiance.id == 0)
                continue;

            glActiveTexture(GL_TEXTURE4);
            glBindTexture(GL_TEXTURE_CUBE_MAP, OpenGL_TextureGL(internal, captured_env->irradiance));
            glActiveTexture(GL_TEXTURE5);
            glBindTexture(GL_TEXTURE_CUBE_MAP, OpenGL_TextureGL(internal, captured_env->prefilter));

            if (!has_global_ibl && captured_env->brdf_lut.id != 0)
            {
                glActiveTexture(GL_TEXTURE8);
                 glBindTexture(GL_TEXTURE_2D, OpenGL_TextureGL(internal, captured_env->brdf_lut));
            }

            Vector3 box_min = Vector3Subtract(probe->position, probe->box_extents);
            Vector3 box_max = Vector3Add(probe->position, probe->box_extents);

            glUniform3fv(OpenGL_GetCachedUniformLocation(internal, probe_program, "u_ProbePosition"), 1, (float*)&probe->position);
            glUniform3fv(OpenGL_GetCachedUniformLocation(internal, probe_program, "u_ProbeBoxMin"), 1, (float*)&box_min);
            glUniform3fv(OpenGL_GetCachedUniformLocation(internal, probe_program, "u_ProbeBoxMax"), 1, (float*)&box_max);
            glUniform1f(OpenGL_GetCachedUniformLocation(internal, probe_program, "u_ProbeBlendDistance"), probe->blend_distance);
            OpenGL_TrackedDrawArrays(internal, GL_TRIANGLES, 0, 6);
        }

        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glDisable(GL_BLEND);
    }



    // --- Local Pass (point light volumes) ---

    GLuint vol_prog = internal->shader_pool[internal->deferred.volume_shader.id].program;
    glUseProgram(vol_prog);

    // Re-bind G-Buffer to the new shader (0, 1, 2)
    glUniform1i(OpenGL_GetCachedUniformLocation(internal, vol_prog, "gPosition"), 0);
    glUniform1i(OpenGL_GetCachedUniformLocation(internal, vol_prog, "gNormal"), 1);
    glUniform1i(OpenGL_GetCachedUniformLocation(internal, vol_prog, "gAlbedoSpec"), 2);

    Matrix4 gl_proj = OpenGL_ProjectionToGL(internal->state.projection_matrix);
    glUniformMatrix4fv(OpenGL_GetCachedUniformLocation(internal, vol_prog, "u_View"), 1, GL_FALSE, (float*)&internal->state.view_matrix);
    glUniformMatrix4fv(OpenGL_GetCachedUniformLocation(internal, vol_prog, "u_Projection"), 1, GL_FALSE, (float*)&gl_proj);
    glUniform3fv(OpenGL_GetCachedUniformLocation(internal, vol_prog, "u_ViewPos"), 1, (float*)&internal->state.camera_pos);
    glUniform2f(OpenGL_GetCachedUniformLocation(internal, vol_prog, "u_ScreenSize"), (float)internal->state.render_width, (float)internal->state.render_height);

    glActiveTexture(GL_TEXTURE6); 
    glUniform1i(OpenGL_GetCachedUniformLocation(internal, vol_prog, "pointShadowMap"), 6);


    // --- Additive Blending ---
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);

    glBindVertexArray(internal->deferred.sphere_vao);

    int shadow_point_index = 0;
    for (uint32_t i = 0; i < internal->state.point_light_count && ibl_debug_mode == 0; i++)
    {
        PointLightData* pl = &internal->state.point_lights[i];

        if (internal->state.settings.enable_shadows && pl->casts_shadows && shadow_point_index < MAX_SHADOW_CASTING_POINT_LIGHTS)
        {
            glBindTexture(GL_TEXTURE_CUBE_MAP, internal->shadow.pointDepthMaps[shadow_point_index]);
            glUniform1i(OpenGL_GetCachedUniformLocation(internal, vol_prog, "u_ShadowIndex"), shadow_point_index);
            shadow_point_index++;
        }
        else
        {
            glUniform1i(OpenGL_GetCachedUniformLocation(internal, vol_prog, "u_ShadowIndex"), -1);
        }
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, vol_prog, "u_FarPlane"), 100.0f); // Match the projection matrix

        float radius = OpenGL_LocalLightRadius(pl->color, pl->intensity, pl->constant, pl->linear, pl->quadratic);

        if (radius <= 0.0f)
            continue;

        float volume_radius = radius * 1.2f;

        // Transform the Sphere (Scale -> Translate)
        Matrix4 model = Matrix4Translate(pl->position);
        model = Matrix4Multiply(model, Matrix4Scale((Vector3){volume_radius, volume_radius, volume_radius}));

        glUniformMatrix4fv(OpenGL_GetCachedUniformLocation(internal, vol_prog, "u_Model"), 1, GL_FALSE, (float*)&model);

        // Upload exactly one light's data
        glUniform3fv(OpenGL_GetCachedUniformLocation(internal, vol_prog, "u_LightPos"), 1, (float*)&pl->position);
        glUniform3fv(OpenGL_GetCachedUniformLocation(internal, vol_prog, "u_LightColor"), 1, (float*)&pl->color);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, vol_prog, "u_Intensity"), pl->intensity);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, vol_prog, "u_Constant"), pl->constant);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, vol_prog, "u_Linear"), pl->linear);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, vol_prog, "u_Quadratic"), pl->quadratic);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, vol_prog, "u_Radius"), radius);

        // Draw Sphere
        OpenGL_TrackedDrawElements(internal, GL_TRIANGLES, internal->deferred.sphere_index_count, GL_UNSIGNED_INT, 0);
    }



    // --- Local Pass (spot light volumes) ---

    GLuint spot_prog = internal->shader_pool[internal->deferred.spot_volume_shader.id].program;
    glUseProgram(spot_prog);

    glUniform1i(OpenGL_GetCachedUniformLocation(internal, spot_prog, "gPosition"), 0);
    glUniform1i(OpenGL_GetCachedUniformLocation(internal, spot_prog, "gNormal"), 1);
    glUniform1i(OpenGL_GetCachedUniformLocation(internal, spot_prog, "gAlbedoSpec"), 2);

    // Bind the spotlight shadow map array to texture unit 5
    glActiveTexture(GL_TEXTURE5); 
    glBindTexture(GL_TEXTURE_2D_ARRAY, internal->shadow.spotDepthMapTextureArray); 
    glUniform1i(OpenGL_GetCachedUniformLocation(internal, spot_prog, "spotShadowMap"), 5);
    
    gl_proj = OpenGL_ProjectionToGL(internal->state.projection_matrix);
    glUniformMatrix4fv(OpenGL_GetCachedUniformLocation(internal, spot_prog, "u_View"), 1, GL_FALSE, (float*)&internal->state.view_matrix);
    glUniformMatrix4fv(OpenGL_GetCachedUniformLocation(internal, spot_prog, "u_Projection"), 1, GL_FALSE, (float*)&gl_proj);
    glUniform3fv(OpenGL_GetCachedUniformLocation(internal, spot_prog, "u_ViewPos"), 1, (float*)&internal->state.camera_pos);
    glUniform2f(OpenGL_GetCachedUniformLocation(internal, spot_prog, "u_ScreenSize"), (float)internal->state.render_width, (float)internal->state.render_height);


    int shadow_spot_index = 0;
    for (uint32_t i = 0; i < internal->state.spot_light_count && ibl_debug_mode == 0; i++)
    {
        SpotLightData* sl = &internal->state.spot_lights[i];

        if (internal->state.settings.enable_shadows && sl->casts_shadows && shadow_spot_index < MAX_SHADOW_CASTING_SPOTLIGHTS)
        {
            // Upload the specific light-space matrix for this spotlight
            Matrix4 gl_spot_matrix = OpenGL_ProjectionToGL(internal->state.spot_light_matrices[shadow_spot_index]);
            glUniformMatrix4fv(OpenGL_GetCachedUniformLocation(internal, spot_prog, "u_LightSpaceMatrix"), 1, GL_FALSE, (float*)&gl_spot_matrix);
            glUniform1i(OpenGL_GetCachedUniformLocation(internal, spot_prog, "u_ShadowIndex"), shadow_spot_index);
            shadow_spot_index++;
        }
        else
        {
            glUniform1i(OpenGL_GetCachedUniformLocation(internal, spot_prog, "u_ShadowIndex"), -1);
        }

        float radius = OpenGL_LocalLightRadius(sl->color, sl->intensity, sl->constant, sl->linear, sl->quadratic);

        if (radius <= 0.0f)
            continue;

        float volume_radius = radius * 1.2f;

        Matrix4 model = Matrix4Translate(sl->position);
        model = Matrix4Multiply(model, Matrix4Scale((Vector3){volume_radius, volume_radius, volume_radius}));

        glUniformMatrix4fv(OpenGL_GetCachedUniformLocation(internal, spot_prog, "u_Model"), 1, GL_FALSE, (float*)&model);

        glUniform3fv(OpenGL_GetCachedUniformLocation(internal, spot_prog, "u_LightPos"), 1, (float*)&sl->position);
        glUniform3fv(OpenGL_GetCachedUniformLocation(internal, spot_prog, "u_LightDir"), 1, (float*)&sl->direction);
        glUniform3fv(OpenGL_GetCachedUniformLocation(internal, spot_prog, "u_LightColor"), 1, (float*)&sl->color);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, spot_prog, "u_Intensity"), sl->intensity);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, spot_prog, "u_Constant"), sl->constant);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, spot_prog, "u_Linear"), sl->linear);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, spot_prog, "u_Quadratic"), sl->quadratic);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, spot_prog, "u_Radius"), radius);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, spot_prog, "u_CutOff"), sl->inner_cut_off);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, spot_prog, "u_OuterCutOff"), sl->outer_cut_off);

        OpenGL_TrackedDrawElements(internal, GL_TRIANGLES, internal->deferred.sphere_index_count, GL_UNSIGNED_INT, 0);
    }


    // --- Restore pipeline defaults ---
    glDisable(GL_BLEND);
    glCullFace(GL_BACK);

    // Convert the completed linear lighting buffer to the display color space.
    OpenGL_BindOutputFramebuffer(internal);
    glViewport(0, 0, internal->state.window_width, internal->state.window_height);

    GLuint post_prog = internal->shader_pool[internal->deferred.post_shader.id].program;
    glUseProgram(post_prog);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, internal->deferred.lighting_texture);
    glUniform1i(OpenGL_GetCachedUniformLocation(internal, post_prog, "hdrLightingMap"), 0);
    OpenGL_UploadCommonUniforms(internal, post_prog, &internal->state);

    glBindVertexArray(internal->quad_vao);
    OpenGL_TrackedDrawArrays(internal, GL_TRIANGLES, 0, 6);

    glEnable(GL_DEPTH_TEST);
}










// Computes and blurs the SSAO texture
void ExecuteSSAOPass(OpenGL_Backend* internal)
{
    uint32_t ssao_width = internal->state.render_width / 2;
    uint32_t ssao_height = internal->state.render_height / 2;
    if (ssao_width < 1) ssao_width = 1;
    if (ssao_height < 1) ssao_height = 1;
    glViewport(0, 0, ssao_width, ssao_height);

    // --- Compute Pass ---
    glBindFramebuffer(GL_FRAMEBUFFER, internal->ssao.ssaoFBO);
    glClear(GL_COLOR_BUFFER_BIT);

    GLuint ssao_prog = internal->shader_pool[internal->ssao.ssao_shader.id].program;
    glUseProgram(ssao_prog);

    OpenGL_UploadFrameUBO(internal, internal->state.render_width, internal->state.render_height);

    GLSL_SSAOPassBlock ssao_block = {0};
    for (int i = 0; i < 16; i++)
    {
        ssao_block.samples[i][0] = internal->ssao.kernel[i].x;
        ssao_block.samples[i][1] = internal->ssao.kernel[i].y;
        ssao_block.samples[i][2] = internal->ssao.kernel[i].z;
    }
    ssao_block.params[0] = 0.5f;  // radius
    ssao_block.params[1] = 0.025f; // bias
    ssao_block.params[2] = (float)internal->state.render_width / 4.0f;
    ssao_block.params[3] = (float)internal->state.render_height / 4.0f;
    ssao_block.counts[0] = 16;
    OpenGL_UploadUBO(internal, OPENGL_UBO_PASS, &ssao_block, sizeof(ssao_block));

    glActiveTexture(GL_TEXTURE0 + OPENGL_TEX_SLOT_NORMAL);
    glBindTexture(GL_TEXTURE_2D, internal->ssao.gPosition);
    glActiveTexture(GL_TEXTURE0 + OPENGL_TEX_SLOT_METALLIC);
    glBindTexture(GL_TEXTURE_2D, internal->ssao.gNormal);
    glActiveTexture(GL_TEXTURE0 + OPENGL_TEX_SLOT_AO);
    glBindTexture(GL_TEXTURE_2D, internal->ssao.noiseTexture);

    glBindVertexArray(internal->quad_vao);
    OpenGL_TrackedDrawArrays(internal, GL_TRIANGLES, 0, 6);

    // --- Blur Pass ---
    glBindFramebuffer(GL_FRAMEBUFFER, internal->ssao.ssaoBlurFBO);
    glClear(GL_COLOR_BUFFER_BIT);

    GLuint blur_prog = internal->shader_pool[internal->ssao.blur_shader.id].program;
    glUseProgram(blur_prog);

    glActiveTexture(GL_TEXTURE0 + OPENGL_TEX_SLOT_ALBEDO);
    glBindTexture(GL_TEXTURE_2D, internal->ssao.ssaoColorBuffer);

    glBindVertexArray(internal->quad_vao);
    OpenGL_TrackedDrawArrays(internal, GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
}










// Executes a forward rendering loop. Probe capture forces the engine's linear forward shaders so custom display shaders cannot tone-map captured radiance.
static void OpenGL_RenderCommandBatchMode(OpenGL_Backend* internal, uint32_t start_idx, uint32_t end_idx, bool probe_capture)
{
    uint32_t current_shader = 0;
    uint32_t current_material = UINT32_MAX;
    uint32_t current_mesh = UINT32_MAX;
    Frustum view_frustum = OpenGL_ExtractViewFrustum(&internal->state);

    for (uint32_t i = start_idx; i < end_idx; i++)
    {
        RenderItem* cmd = &internal->command_queue[i];
        if (!internal->mesh_pool[cmd->mesh.id].active)
            continue;

        if (probe_capture && (cmd->flags & RENDER_ITEM_PROBE_CAPTURE) == 0)
            continue;

        if (!OpenGL_ItemInFrustum(cmd, &view_frustum))
            continue;

        ShaderHandle target_handle = probe_capture ? (ShaderHandle){0} : OpenGL_MaterialShader(internal, cmd->material);
        if (target_handle.id == 0)
            target_handle = (cmd->bone_matrices != NULL && internal->mesh_pool[cmd->mesh.id].is_skinned) ? internal->forward.animated_shader : internal->forward.default_shader;

        GLShader* gl_shader = &internal->shader_pool[target_handle.id];
        if (!gl_shader->active)
            continue;

        if (current_shader != target_handle.id)
        {
            glUseProgram(gl_shader->program);
            current_shader = target_handle.id;
            current_material = UINT32_MAX;

            Matrix4 gl_proj = OpenGL_ProjectionToGL(internal->state.projection_matrix);
            glUniformMatrix4fv(OpenGL_GetCachedUniformLocation(internal, gl_shader->program, "u_View"), 1, GL_FALSE, (float*)&internal->state.view_matrix);
            glUniformMatrix4fv(OpenGL_GetCachedUniformLocation(internal, gl_shader->program, "u_Projection"), 1, GL_FALSE, (float*)&gl_proj);
            glUniform3fv(OpenGL_GetCachedUniformLocation(internal, gl_shader->program, "u_ViewPos"), 1, (float*)&internal->state.camera_pos);
            glUniform2f(OpenGL_GetCachedUniformLocation(internal, gl_shader->program, "u_ScreenSize"), (float)internal->state.window_width, (float)internal->state.window_height);

            OpenGL_UploadShadowUniforms(internal, gl_shader->program, &internal->state);
            OpenGL_BindSSAOTexture(internal, gl_shader->program);

            glActiveTexture(GL_TEXTURE6);
            glBindTexture(GL_TEXTURE_2D_ARRAY, internal->shadow.depthMapTextureArray);
            glUniform1i(OpenGL_GetCachedUniformLocation(internal, gl_shader->program, "shadowMap"), 6);

            GLint enable_ssao_loc = OpenGL_GetCachedUniformLocation(internal, gl_shader->program, "u_EnableSSAO");
            if (enable_ssao_loc != -1)
                glUniform1i(enable_ssao_loc, probe_capture ? 0 : (internal->state.settings.enable_ssao ? 1 : 0));

            OpenGL_UploadLightUniforms(internal, gl_shader->program, &internal->state);

            GLint capture_loc = OpenGL_GetCachedUniformLocation(internal, gl_shader->program, "u_CaptureLinearRadiance");
            if (capture_loc != -1)
                glUniform1i(capture_loc, probe_capture ? 1 : 0);

            if (probe_capture)
            {
                GLint ambient_loc = OpenGL_GetCachedUniformLocation(internal, gl_shader->program, "u_GlobalAmbientIllumination");
                if (ambient_loc != -1)
                    glUniform1f(ambient_loc, 0.0f);
            }
        }

        bool material_changed = current_material != cmd->material.id;
        OpenGL_ApplyMaterial(internal, gl_shader->program, cmd->material, cmd->color, false, material_changed);
        current_material = cmd->material.id;

        glUniformMatrix4fv(OpenGL_GetCachedUniformLocation(internal, gl_shader->program, "u_Model"), 1, GL_FALSE, (float*)&cmd->transform);
        glUniform1f(OpenGL_GetCachedUniformLocation(internal, gl_shader->program, "u_ReceiveShadows"), (!probe_capture && (cmd->flags & RENDER_ITEM_RECEIVE_SHADOWS)) ? 1.0f : 0.0f);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, gl_shader->program, "u_Unlit"), (cmd->flags & RENDER_ITEM_UNLIT) ? 1 : 0);
        glUniform1i(OpenGL_GetCachedUniformLocation(internal, gl_shader->program, "u_SDFAlpha"), (cmd->flags & RENDER_ITEM_SDF_ALPHA) ? 1 : 0);

        GLint bone_loc = OpenGL_GetCachedUniformLocation(internal, gl_shader->program, "u_BoneMatrices");
        if (bone_loc != -1)
        {
            // if (cmd->bone_matrices != NULL)
            if (cmd->bone_matrices != NULL && internal->mesh_pool[cmd->mesh.id].is_skinned)
            {
                glUniformMatrix4fv(bone_loc, MAX_BONES, GL_FALSE, (float*)cmd->bone_matrices);
            }
            else
            {
                static Matrix4 identity_bones[MAX_BONES];
                static bool initialized = false;

                if (!initialized)
                {
                    for (int b = 0; b < MAX_BONES; b++)
                        identity_bones[b] = Matrix4Identity();

                    initialized = true;
                }
                glUniformMatrix4fv(bone_loc, MAX_BONES, GL_FALSE, (float*)identity_bones);
            }
        }

        GLMesh* gl_mesh = &internal->mesh_pool[cmd->mesh.id];
        if (current_mesh != cmd->mesh.id)
        {
            glBindVertexArray(gl_mesh->vao);
            current_mesh = cmd->mesh.id;
        }

        OpenGL_TrackedDrawElements(internal, GL_TRIANGLES, gl_mesh->index_count, GL_UNSIGNED_INT, 0);
    }
}










void OpenGL_RenderCommandBatch(OpenGL_Backend* internal, uint32_t start_idx, uint32_t end_idx)
{
    OpenGL_RenderCommandBatchMode(internal, start_idx, end_idx, false);
}










static void OpenGL_ReleaseProbeEnvironment(OpenGL_Backend* internal, EnvironmentMapHandle handle)
{
    OpenGL_DestroyEnvMapInternal(internal, handle);
}





static EnvironmentMapHandle OpenGL_ReserveProbeEnvironment(OpenGL_Backend* internal)
{
    EnvironmentMapHandle invalid = {0};
    uint32_t env_id = 0;
    for (uint32_t i = 1; i < MAX_RESOURCES; i++)
    {
        if (!internal->env_map_pool[i].active)
        {
            env_id = i;
            break;
        }
    }

    if (env_id == 0)
        return invalid;

    uint32_t ids[3] = {0, 0, 0};
    uint32_t found = 0;

    for (uint32_t i = 4; i < MAX_RESOURCES && found < 3; i++)
    {
        if (!internal->texture_pool[i].active)
        {
            ids[found++] = i;
            internal->texture_pool[i].active = true;
            internal->texture_pool[i].id = 0;
        }
    }

    if (found != 3)
    {
        for (uint32_t i = 0; i < found; i++)
            internal->texture_pool[ids[i]].active = false;

        return invalid;
    }

    GLEnvironmentMap* env = &internal->env_map_pool[env_id];
    memset(env, 0, sizeof(*env));
    env->active = true;
    env->skybox = (TextureHandle){ids[0]};
    env->irradiance = (TextureHandle){ids[1]};
    env->prefilter = (TextureHandle){ids[2]};
    GLEnvironmentMap* probe_src = OpenGL_GetEnvMap(internal, internal->state.probe_source_env_map);
    env->brdf_lut = probe_src ? probe_src->brdf_lut : (TextureHandle){0};
    env->has_ibl = true;
    env->owns_skybox = true;
    env->owns_irradiance = true;
    env->owns_prefilter = true;
    env->owns_brdf_lut = false;


    return (EnvironmentMapHandle){env_id};;
}










static void OpenGL_GetCubemapCaptureMatrices(Matrix4* projection, Matrix4 views[6], Vector3 position)
{
    *projection = OpenGL_ProjectionToGL(Matrix4Perspective(90.0f * (3.14159265359f / 180.0f), 1.0f, 0.1f, 500.0f));
    views[0] = Matrix4LookAt(position, Vector3Add(position, (Vector3){ 1, 0, 0}), (Vector3){0,-1, 0});
    views[1] = Matrix4LookAt(position, Vector3Add(position, (Vector3){-1, 0, 0}), (Vector3){0,-1, 0});
    views[2] = Matrix4LookAt(position, Vector3Add(position, (Vector3){ 0, 1, 0}), (Vector3){0, 0, 1});
    views[3] = Matrix4LookAt(position, Vector3Add(position, (Vector3){ 0,-1, 0}), (Vector3){0, 0,-1});
    views[4] = Matrix4LookAt(position, Vector3Add(position, (Vector3){ 0, 0, 1}), (Vector3){0,-1, 0});
    views[5] = Matrix4LookAt(position, Vector3Add(position, (Vector3){ 0, 0,-1}), (Vector3){0,-1, 0});
}










static bool OpenGL_ConvolveProbeCubemap(OpenGL_Backend* internal, GLEnvironmentMap* environment, GLuint radiance_cubemap)
{
    Matrix4 capture_projection;
    Matrix4 capture_views[6];
    OpenGL_GetCubemapCaptureMatrices(&capture_projection, capture_views, (Vector3){0, 0, 0});

    GLuint irradiance_map = 0;
    glGenTextures(1, &irradiance_map);
    glBindTexture(GL_TEXTURE_CUBE_MAP, irradiance_map);

    for (uint32_t face = 0; face < 6; face++)
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, GL_RGB16F, 32, 32, 0, GL_RGB, GL_FLOAT, NULL);
    
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glBindFramebuffer(GL_FRAMEBUFFER, internal->ibl.capture_fbo);
    glBindRenderbuffer(GL_RENDERBUFFER, internal->ibl.capture_rbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, 32, 32);
    glDrawBuffer(GL_COLOR_ATTACHMENT0);

    GLuint program = internal->shader_pool[internal->ibl.irradiance_convolution.id].program;
    glUseProgram(program);
    glActiveTexture(GL_TEXTURE0 + OPENGL_TEX_SLOT_ALBEDO);
    glBindTexture(GL_TEXTURE_CUBE_MAP, radiance_cubemap);
    glViewport(0, 0, 32, 32);

    GLSL_IBLPassBlock ibl_block = {0};
    ibl_block.projection = capture_projection;

    for (uint32_t face = 0; face < 6; face++)
    {
        ibl_block.view = capture_views[face];
        OpenGL_UploadUBO(internal, OPENGL_UBO_PASS, &ibl_block, sizeof(ibl_block));
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, irradiance_map, 0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glBindVertexArray(internal->skybox.vao);
        OpenGL_TrackedDrawArrays(internal, GL_TRIANGLES, 0, 36);
    }

    GLuint prefilter_map = 0;
    glGenTextures(1, &prefilter_map);
    glBindTexture(GL_TEXTURE_CUBE_MAP, prefilter_map);
    
    for (uint32_t face = 0; face < 6; face++)
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, GL_RGB16F, 128, 128, 0, GL_RGB, GL_FLOAT, NULL);
    
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);

    program = internal->shader_pool[internal->ibl.prefilter.id].program;
    glUseProgram(program);
    glActiveTexture(GL_TEXTURE0 + OPENGL_TEX_SLOT_ALBEDO);
    glBindTexture(GL_TEXTURE_CUBE_MAP, radiance_cubemap);

    const uint32_t mip_count = 5;
    for (uint32_t mip = 0; mip < mip_count; mip++)
    {
        uint32_t mip_width = 128u >> mip;
        uint32_t mip_height = 128u >> mip;
        glBindRenderbuffer(GL_RENDERBUFFER, internal->ibl.capture_rbo);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, mip_width, mip_height);
        glViewport(0, 0, mip_width, mip_height);
        ibl_block.params[0] = (float)mip / (float)(mip_count - 1);

        for (uint32_t face = 0; face < 6; face++)
        {
            ibl_block.view = capture_views[face];
            OpenGL_UploadUBO(internal, OPENGL_UBO_PASS, &ibl_block, sizeof(ibl_block));
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, prefilter_map, mip);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            glBindVertexArray(internal->skybox.vao);
            OpenGL_TrackedDrawArrays(internal, GL_TRIANGLES, 0, 36);
        }
    }

    internal->texture_pool[environment->irradiance.id].id = irradiance_map;
    internal->texture_pool[environment->prefilter.id].id = prefilter_map;

    return true;
}










static bool OpenGL_CaptureReflectionProbe(OpenGL_Backend* internal, const ReflectionProbeData* probe, uint32_t opaque_count, EnvironmentMapHandle* environment)
{
    if (internal->forward.default_shader.id == 0 || internal->ibl.irradiance_convolution.id == 0 || internal->ibl.prefilter.id == 0)
        return false;

    EnvironmentMapHandle handle = OpenGL_ReserveProbeEnvironment(internal);
    if (handle.id == 0)
        return false;

    GLEnvironmentMap* env = OpenGL_GetEnvMap(internal, handle);
    if (!env)
    {
        OpenGL_ReleaseProbeEnvironment(internal, handle);
        return false;
    }

    *environment = handle;

    uint32_t resolution = probe->capture_resolution;
    if (resolution < 32)  resolution = 32;
    if (resolution > 512) resolution = 512;

    GLuint radiance_cubemap = 0;
    glGenTextures(1, &radiance_cubemap);
    glBindTexture(GL_TEXTURE_CUBE_MAP, radiance_cubemap);

    for (uint32_t face = 0; face < 6; face++)
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, GL_RGB16F, resolution, resolution, 0, GL_RGB, GL_FLOAT, NULL);
    
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    internal->texture_pool[env->skybox.id].id = radiance_cubemap;

    Matrix4 saved_view = internal->state.view_matrix;
    Matrix4 saved_projection = internal->state.projection_matrix;
    Vector3 saved_camera_position = internal->state.camera_pos;

    float saved_ambient_strengths[MAX_DIR_LIGHTS];
    for (uint32_t i = 0; i < internal->state.dir_light_count; i++)
    {
        saved_ambient_strengths[i] = internal->state.dir_lights[i].ambient_strength;
        internal->state.dir_lights[i].ambient_strength = 0.0f;
    }

    GLint old_viewport[4];
    GLfloat old_clear_color[4];
    glGetIntegerv(GL_VIEWPORT, old_viewport);
    glGetFloatv(GL_COLOR_CLEAR_VALUE, old_clear_color);

    Matrix4 capture_projection;
    Matrix4 capture_views[6];
    OpenGL_GetCubemapCaptureMatrices(&capture_projection, capture_views, probe->position);
    internal->state.projection_matrix = capture_projection;
    internal->state.camera_pos = probe->position;

    glBindFramebuffer(GL_FRAMEBUFFER, internal->ibl.capture_fbo);
    glBindRenderbuffer(GL_RENDERBUFFER, internal->ibl.capture_rbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, resolution, resolution);
    glDrawBuffer(GL_COLOR_ATTACHMENT0);
    glViewport(0, 0, resolution, resolution);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);

    for (uint32_t face = 0; face < 6; face++)
    {
        internal->state.view_matrix = capture_views[face];
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, radiance_cubemap, 0);
        
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        {
            OpenGL_ReleaseProbeEnvironment(internal, handle);
            *environment = (EnvironmentMapHandle){0};
            internal->state.view_matrix = saved_view;
            internal->state.projection_matrix = saved_projection;
            internal->state.camera_pos = saved_camera_position;
            
            for (uint32_t i = 0; i < internal->state.dir_light_count; i++)
                internal->state.dir_lights[i].ambient_strength = saved_ambient_strengths[i];
            
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(old_viewport[0], old_viewport[1], old_viewport[2], old_viewport[3]);
            glClearColor(old_clear_color[0], old_clear_color[1], old_clear_color[2], old_clear_color[3]);
            glDepthMask(GL_TRUE);
            glDepthFunc(GL_LESS);
            glEnable(GL_CULL_FACE);
            glCullFace(GL_BACK);
            glBindRenderbuffer(GL_RENDERBUFFER, internal->ibl.capture_rbo);
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, 512, 512);

            return false;
        }

        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        OpenGL_RenderCommandBatchMode(internal, 0, opaque_count, true);

        GLEnvironmentMap* probe_src = OpenGL_GetEnvMap(internal, internal->state.probe_source_env_map);
        GLuint probe_src_skybox = probe_src ? OpenGL_TextureGL(internal, probe_src->skybox) : 0;

        if (internal->state.has_probe_source_env_map &&
            probe_src_skybox != 0 &&
            internal->ibl.probe_skybox.id > 0 &&
            internal->shader_pool[internal->ibl.probe_skybox.id].active)
        {
            GLuint sky_program = internal->shader_pool[internal->ibl.probe_skybox.id].program;
            glDepthFunc(GL_LEQUAL);
            glDepthMask(GL_FALSE);
            glDisable(GL_CULL_FACE);
            glUseProgram(sky_program);
            GLSL_SkyboxPassBlock sky_block = {
                .view = capture_views[face],
                .projection = capture_projection,
                .params = { 0.0f, 1.0f, probe_src->has_ibl ? 1.0f : 0.0f, 0.0f }
            };
            OpenGL_UploadUBO(internal, OPENGL_UBO_PASS, &sky_block, sizeof(sky_block));
            glActiveTexture(GL_TEXTURE0 + OPENGL_TEX_SLOT_ALBEDO);
            glBindTexture(GL_TEXTURE_CUBE_MAP, probe_src_skybox);
            glBindVertexArray(internal->skybox.vao);
            OpenGL_TrackedDrawArrays(internal, GL_TRIANGLES, 0, 36);
            glDepthMask(GL_TRUE);
            glDepthFunc(GL_LESS);
            glEnable(GL_CULL_FACE);
        }
    }

    glBindTexture(GL_TEXTURE_CUBE_MAP, radiance_cubemap);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    bool success = OpenGL_ConvolveProbeCubemap(internal, env, radiance_cubemap);
    if (!success)
    {
        OpenGL_ReleaseProbeEnvironment(internal, handle);
        *environment = (EnvironmentMapHandle){0};
    }

    internal->state.view_matrix = saved_view;
    internal->state.projection_matrix = saved_projection;
    internal->state.camera_pos = saved_camera_position;
    for (uint32_t i = 0; i < internal->state.dir_light_count; i++)
        internal->state.dir_lights[i].ambient_strength = saved_ambient_strengths[i];

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(old_viewport[0], old_viewport[1], old_viewport[2], old_viewport[3]);
    glClearColor(old_clear_color[0], old_clear_color[1], old_clear_color[2], old_clear_color[3]);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);

    // Leave the shared IBL capture target in its canonical size so an HDR
    // environment loaded later can immediately render complete 512x512 faces.
    glBindRenderbuffer(GL_RENDERBUFFER, internal->ibl.capture_rbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, 512, 512);
    
    return success;
}










static bool OpenGL_Vector3NearlyEqual(Vector3 a, Vector3 b)
{
    const float epsilon = 0.0001f;
    return fabsf(a.x - b.x) < epsilon &&
           fabsf(a.y - b.y) < epsilon &&
           fabsf(a.z - b.z) < epsilon;
}










static GLReflectionProbe* OpenGL_FindOrCreateReflectionProbe(OpenGL_Backend* internal, uint32_t entity_id)
{
    GLReflectionProbe* free_slot = NULL;
    
    for (uint32_t i = 0; i < MAX_REFLECTION_PROBES; i++)
    {
        GLReflectionProbe* slot = &internal->reflection_probes[i];
        
        if (slot->active && slot->entity_id == entity_id)
            return slot;

        if (!slot->active && !free_slot)
            free_slot = slot;
    }

    if (free_slot)
    {
        memset(free_slot, 0, sizeof(*free_slot));
        free_slot->active = true;
        free_slot->entity_id = entity_id;
    }

    return free_slot;
}










// Records probe results into a result struct
static void OpenGL_RecordProbeResult(OpenGL_Backend* internal, uint32_t entity_id, uint32_t revision, EnvironmentMapHandle environment, bool captured)
{
    if (internal->probe_result_count >= MAX_REFLECTION_PROBES)
        return;
    
    RenderProbeResult* out = &internal->probe_results[internal->probe_result_count++];
    out->entity_id = entity_id;
    out->revision = revision;
    out->environment = environment;
    out->captured = captured;
    out->dirty = !captured;
}










static void OpenGL_UpdateReflectionProbes(OpenGL_Backend* internal, uint32_t opaque_count)
{
    internal->probe_result_count = 0;

    for (uint32_t i = 0; i < MAX_REFLECTION_PROBES; i++)
        internal->reflection_probes[i].seen_this_frame = false;

    for (uint32_t i = 0; i < internal->state.reflection_probe_count; i++)
    {
        const ReflectionProbeData* data = &internal->state.reflection_probes[i];
        GLReflectionProbe* slot = OpenGL_FindOrCreateReflectionProbe(internal, data->entity_id);
        
        if (!slot)
        {
            OpenGL_RecordProbeResult(internal, data->entity_id, data->revision, (EnvironmentMapHandle){0}, false);
            continue;
        }

        slot->seen_this_frame = true;
        GLEnvironmentMap* slot_env = OpenGL_GetEnvMap(internal, slot->environment);
        uint32_t source_skybox_id = internal->state.has_probe_source_env_map ? OpenGL_EnvSkyboxTextureId(internal, internal->state.probe_source_env_map) : 0;
        bool needs_capture =
            slot->captured_revision != data->revision ||
            slot->capture_resolution != data->capture_resolution ||
            slot->captured_global_skybox_id != source_skybox_id ||
            !OpenGL_Vector3NearlyEqual(slot->captured_position, data->position) ||
            slot_env == NULL || slot_env->irradiance.id == 0;

        if (!needs_capture)
        {
            OpenGL_RecordProbeResult(internal, data->entity_id, data->revision, slot->environment, true);
            continue;
        }

        if (slot->environment.id != 0)
            OpenGL_ReleaseProbeEnvironment(internal, slot->environment);
        slot->environment = (EnvironmentMapHandle){0};

        bool capture_succeeded = OpenGL_CaptureReflectionProbe(internal, data, opaque_count, &slot->environment);

        if (capture_succeeded)
        {
            slot->captured_revision = data->revision;
            slot->captured_position = data->position;
            slot->capture_resolution = data->capture_resolution;
            slot->captured_global_skybox_id = source_skybox_id;

            OpenGL_RecordProbeResult(internal, data->entity_id, data->revision, slot->environment, true);
        }
        else
        {
            OpenGL_RecordProbeResult(internal, data->entity_id, data->revision, (EnvironmentMapHandle){0}, false);
            
            OpenGL_LogError(internal, "ERROR: Failed to capture local IBL probe %u", data->entity_id);
        }
    }

    for (uint32_t i = 0; i < MAX_REFLECTION_PROBES; i++)
    {
        GLReflectionProbe* slot = &internal->reflection_probes[i];
        if (slot->active && !slot->seen_this_frame)
        {
            OpenGL_ReleaseProbeEnvironment(internal, slot->environment);
            memset(slot, 0, sizeof(*slot));
        }
    }
}










// Renders the Skybox
void OpenGL_DrawSkybox(OpenGL_Backend* internal)
{
    uint32_t shader_id = internal->skybox.default_shader.id;
    GLEnvironmentMap* env = OpenGL_GetEnvMap(internal, internal->state.env_map);
    uint32_t tex_id = env ? env->skybox.id : 0;

    // Validate both handles so a stale ID can't bind a program.
    if (shader_id >= MAX_RESOURCES || !internal->shader_pool[shader_id].active)
        return;
    if (tex_id >= MAX_RESOURCES || !internal->texture_pool[tex_id].active)
        return;

    if (shader_id != 0 && tex_id != 0)
    {
        glDepthFunc(GL_LEQUAL);
        glDisable(GL_CULL_FACE);

        GLuint prog = internal->shader_pool[shader_id].program;
        glUseProgram(prog);
        
        GLSL_SkyboxPassBlock sky_block = {
            .view = internal->state.view_matrix,
            .projection = OpenGL_ProjectionToGL(internal->state.projection_matrix),
            .params = {
                internal->state.settings.gamma,
                internal->state.settings.exposure > 0.001f ? internal->state.settings.exposure : 1.0f,
                env->has_ibl ? 1.0f : 0.0f,
                0.0f
            }
        };
        OpenGL_UploadUBO(internal, OPENGL_UBO_PASS, &sky_block, sizeof(sky_block));

        glActiveTexture(GL_TEXTURE0 + OPENGL_TEX_SLOT_ALBEDO);
        glBindTexture(GL_TEXTURE_CUBE_MAP, internal->texture_pool[tex_id].id);
        
        glBindVertexArray(internal->skybox.vao);
        OpenGL_TrackedDrawArrays(internal, GL_TRIANGLES, 0, 36); 
        glBindVertexArray(0);
        
        glDepthFunc(GL_LESS);
        glEnable(GL_CULL_FACE);
    }
}










// Copies view state, resets baseline GL state, clears the output FBO, and binds the shadow array
static void OpenGL_PrepareView(OpenGL_Backend* internal, const RenderView* view)
{
    internal->state.view_matrix = view->view_matrix;
    internal->state.projection_matrix = view->projection_matrix;
    internal->state.camera_pos = view->camera_pos;
    internal->state.clear_flags = view->clear_flags;
    internal->state.clear_color = view->clear_color;
    internal->state.has_env_map = view->has_env_map;
    internal->state.output_fbo = OpenGL_GetRenderTargetFBO(internal, view->target);

    // A host may share this context, so restore the state the clear and passes below rely on
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

    OpenGL_BindOutputFramebuffer(internal);
    GLbitfield clear_mask = 0;
    if (view->clear_flags & RENDER_CLEAR_COLOR)
    {
        glClearColor(view->clear_color.r, view->clear_color.g, view->clear_color.b, view->clear_color.a);
        clear_mask |= GL_COLOR_BUFFER_BIT;
    }
    if (view->clear_flags & RENDER_CLEAR_DEPTH)
    {
        clear_mask |= GL_DEPTH_BUFFER_BIT;
    }
    if (view->clear_flags & RENDER_CLEAR_STENCIL)
    {
        clear_mask |= GL_STENCIL_BUFFER_BIT;
    }
    if (clear_mask != 0)
    {
        glClear(clear_mask);
    }

    // Bind the shadow map texture array to texture unit 1
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_ARRAY, internal->shadow.depthMapTextureArray);
    glActiveTexture(GL_TEXTURE0);
}










// Copies lights, probes, environment, and post-process state; requires view matrices to be set first
static void OpenGL_PrepareLighting(OpenGL_Backend* internal, const RenderLighting* lighting)
{
    internal->state.shadow_camera_pos = lighting->shadow_camera_pos;
    internal->state.camera_forward = lighting->camera_forward;
    internal->state.camera_right = lighting->camera_right;
    internal->state.camera_up = lighting->camera_up;
    internal->state.shadow_camera_near = lighting->camera_near;
    internal->state.shadow_camera_far = lighting->camera_far;
    internal->state.shadow_camera_fov = lighting->camera_fov;
    internal->state.shadow_camera_aspect = lighting->camera_aspect;


    // Copy Directional Lights
    internal->state.dir_light_count = lighting->dir_lights ? lighting->dir_light_count : 0;
    if (internal->state.dir_light_count > MAX_DIR_LIGHTS)
        internal->state.dir_light_count = MAX_DIR_LIGHTS;
    for (uint32_t i = 0; i < internal->state.dir_light_count; i++)
        internal->state.dir_lights[i] = lighting->dir_lights[i];

    // Copy Point Lights
    internal->state.point_light_count = lighting->point_lights ? lighting->point_light_count : 0;
    if (internal->state.point_light_count > MAX_POINT_LIGHTS)
        internal->state.point_light_count = MAX_POINT_LIGHTS;
    for (uint32_t i = 0; i < internal->state.point_light_count; i++)
        internal->state.point_lights[i] = lighting->point_lights[i];
        
    // Copy Spot Lights
    internal->state.spot_light_count = lighting->spot_lights ? lighting->spot_light_count : 0;
    if (internal->state.spot_light_count > MAX_SPOT_LIGHTS)
        internal->state.spot_light_count = MAX_SPOT_LIGHTS;
    for (uint32_t i = 0; i < internal->state.spot_light_count; i++)
        internal->state.spot_lights[i] = lighting->spot_lights[i];

    OpenGL_ApplyLocalLightBudget(internal);

    internal->state.reflection_probe_count = lighting->reflection_probes ? lighting->reflection_probe_count : 0;
    if (internal->state.reflection_probe_count > MAX_REFLECTION_PROBES)
        internal->state.reflection_probe_count = MAX_REFLECTION_PROBES;

    for (uint32_t i = 0; i < internal->state.reflection_probe_count; i++)
        internal->state.reflection_probes[i] = lighting->reflection_probes[i];

    internal->state.env_map = lighting->env_map;
    internal->state.has_probe_source_env_map = lighting->has_probe_source_env_map;
    internal->state.probe_source_env_map = lighting->probe_source_env_map;
    internal->state.settings.enable_ssao = lighting->enable_ssao;
    internal->state.global_ambient_color = lighting->global_ambient_color;
    internal->state.global_ambient_illumination = lighting->global_ambient_illumination;

    if (lighting->gamma > 0.01f)
        internal->state.settings.gamma = lighting->gamma;
    else
        internal->state.settings.gamma = internal->state.settings.gamma > 0.01f ? internal->state.settings.gamma : 2.2f;

    if (lighting->exposure > 0.001f)
        internal->state.settings.exposure = lighting->exposure;
    else
        internal->state.settings.exposure = 1.0f;
}










// Returns the probe results and count
uint32_t OpenGL_GetProbeResults(Renderer* r, RenderProbeResult* out, uint32_t max_count)
{
    if (!r || !r->backend_internal_data)
        return 0;

    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;
    if (!out)
        return internal->probe_result_count;
    
    uint32_t count = internal->probe_result_count;
    if (count > max_count)
        count = max_count;
    
    for (uint32_t i = 0; i < count; i++)
        out[i] = internal->probe_results[i];
    
    return count;
}










// Puts all OpenGL stats into the output
void OpenGL_GetStats(Renderer* r, RenderStats* out)
{
    if (!out)
        return;

    memset(out, 0, sizeof(*out));
    if (!r || !r->backend_internal_data)
        return;
    
    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;
    *out = internal->stats.published;
}










// Compare render commands (for sorting)
static int CompareRenderCommands(const void* a, const void* b)
{
    RenderItem* cmdA = (RenderItem*)a;
    RenderItem* cmdB = (RenderItem*)b;
    bool a_transparent = (cmdA->flags & RENDER_ITEM_TRANSPARENT) != 0;
    bool b_transparent = (cmdB->flags & RENDER_ITEM_TRANSPARENT) != 0;

    // Opaque commands are first
    if (a_transparent != b_transparent)
        return (int)a_transparent - (int)b_transparent;

    // If transparent, sort back to front
    if (a_transparent)
    {
        if (cmdA->depth_distance < cmdB->depth_distance) return  1;
        if (cmdA->depth_distance > cmdB->depth_distance) return -1;
        return 0;
    }

    // Opaque geometry can be reordered freely. Group by the G-buffer shader
    // variant first, then material and mesh to reduce program, texture, and VAO changes.
    bool a_skinned = cmdA->bone_matrices != NULL;
    bool b_skinned = cmdB->bone_matrices != NULL;

    if (a_skinned != b_skinned)
        return (int)a_skinned - (int)b_skinned;

    if (cmdA->material.id < cmdB->material.id) return -1;
    if (cmdA->material.id > cmdB->material.id) return 1;
    if (cmdA->mesh.id < cmdB->mesh.id) return -1;
    if (cmdA->mesh.id > cmdB->mesh.id) return 1;
    
    return 0;
}










// Copies items into the backend queue, sorts them, records stats, and returns the first transparent index
static uint32_t OpenGL_BuildCommandQueue(OpenGL_Backend* internal, const RenderItem* items, uint32_t item_count)
{
    uint32_t count = items ? item_count : 0;
    uint32_t max_items = OpenGL_MaxDrawItems(internal);

    if (count > max_items)
        count = max_items;

    if (count > 0)
        memcpy(internal->command_queue, items, sizeof(RenderItem) * count);

    internal->command_count = count;

    // Sort the command queue (opaque grouped by shader/material/mesh, transparent back-to-front)
    if (count > 1)
        qsort(internal->command_queue, internal->command_count, sizeof(RenderItem), CompareRenderCommands);

    // Find where the transparent commands begin
    uint32_t transparent_start_idx = count;
    for (uint32_t i = 0; i < count; i++)
    {
        if (internal->command_queue[i].flags & RENDER_ITEM_TRANSPARENT)
        {
            transparent_start_idx = i;
            break;
        }
    }

    if (internal->stats.frame_active)
    {
        internal->stats.current.items_submitted += count;
        internal->stats.current.opaque_items += transparent_start_idx;
        internal->stats.current.transparent_items += count - transparent_start_idx;
    }

    return transparent_start_idx;
}










// Executes shadow, probe, deferred, skybox, and transparent passes for the prepared view
static void OpenGL_ExecuteWorldPasses(OpenGL_Backend* internal, uint32_t transparent_start_idx)
{
    glViewport(0, 0, internal->state.window_width, internal->state.window_height);

    // Shadows first so probe capture and deferred lighting use this frame's maps
    if (internal->state.settings.enable_shadows)
        OpenGL_ExecuteShadowPass(internal);

    // Generate dirty local probes from the complete static opaque queue before the camera's normal deferred pass consumes that queue.
    OpenGL_StatsBeginPass(internal, RENDER_TIMED_PASS_REFLECTION_PROBES);
    OpenGL_UpdateReflectionProbes(internal, transparent_start_idx);
    OpenGL_StatsEndPass(internal);



    // --- Deferred pipeline ---

    glEnable(GL_CULL_FACE);

    // Generate the G_Buffer for opaque objects
    OpenGL_StatsBeginPass(internal, RENDER_TIMED_PASS_GBUFFER);
    ExecuteGBufferPass(internal, transparent_start_idx);
    OpenGL_StatsEndPass(internal);
    
    // Calculate SSAO if enabled and shaders exist
    if (internal->state.settings.enable_ssao && internal->ssao.g_buffer_shader.id != 0 &&
        internal->ssao.ssao_shader.id != 0 && internal->ssao.blur_shader.id != 0)
    {
        OpenGL_StatsBeginPass(internal, RENDER_TIMED_PASS_SSAO);
        ExecuteSSAOPass(internal);
        OpenGL_StatsEndPass(internal);
    }

    // Deferred lighting pass
    OpenGL_StatsBeginPass(internal, RENDER_TIMED_PASS_LIGHTING);
    ExecuteDeferredLightingPass(internal);
    OpenGL_StatsEndPass(internal);



    // --- Forward pipeline (For Skybox and Transparent Geometry) ---

    // Upscale opaque depth with nearest sampling so native-resolution skybox and transparents depth-test against it.
    glBindFramebuffer(GL_READ_FRAMEBUFFER, internal->ssao.gBufferFBO);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, internal->state.output_fbo);
    glBlitFramebuffer(0, 0, internal->state.render_width, internal->state.render_height,
                      0, 0, internal->state.window_width, internal->state.window_height,
                      GL_DEPTH_BUFFER_BIT, GL_NEAREST);

    OpenGL_BindOutputFramebuffer(internal);
    glViewport(0, 0, internal->state.window_width, internal->state.window_height);

    // Draw Skybox
    if (internal->state.has_env_map && internal->state.settings.enable_skybox)
        OpenGL_DrawSkybox(internal);

    // Draw transparents using the forward renderer
    if (transparent_start_idx < internal->command_count && internal->state.settings.enable_transparency)
    {
        OpenGL_StatsBeginPass(internal, RENDER_TIMED_PASS_TRANSPARENT);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE); // Protect depth buffer from transparent overlap
        glDisable(GL_CULL_FACE);

        OpenGL_RenderCommandBatch(internal, transparent_start_idx, internal->command_count);

        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE); // Restore depth writing
        glEnable(GL_CULL_FACE);
        OpenGL_StatsEndPass(internal);
    }

    glBindVertexArray(0);
}










// Draws a complete view snapshot using caller-owned item and bone arrays valid for this call
void OpenGL_DrawWorld(Renderer* r, const RenderWorld* world)
{
    if (!r || !world)
        return;

    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;
    OpenGL_PrepareView(internal, &world->view);
    OpenGL_PrepareLighting(internal, &world->lighting);

    uint32_t transparent_start_idx = OpenGL_BuildCommandQueue(internal, world->items, world->item_count);
    OpenGL_ExecuteWorldPasses(internal, transparent_start_idx);
}










// Atomically renders one complete frame (resize, views, overlays, result capture, and present)
void OpenGL_DrawFrame(Renderer* r, const RenderFrame* frame, RenderFrameResult* out_result)
{
    if (out_result)
        memset(out_result, 0, sizeof(*out_result));

    if (!r || !frame)
        return;

    if (out_result)
        out_result->frame_id = frame->frame_id;

    if (frame->width > 0 && frame->height > 0)
        OpenGL_Resize(r, frame->width, frame->height);

    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;
    OpenGL_StatsBeginFrame(internal, frame->frame_id);

    RenderLighting lighting;
    RenderFrame_FillLighting(frame, &lighting);
    
    for (uint32_t v = 0; v < frame->view_count; v++)
    {
        OpenGL_StatsBeginView(internal, v);
        const RenderFrameView* view_slot = &frame->views[v];
        RenderWorld world = {
            .view = view_slot->view,
            .lighting = lighting,
            .items = view_slot->item_count > 0 ? &frame->items[view_slot->item_start] : NULL,
            .item_count = view_slot->item_count
        };

        OpenGL_DrawWorld(r, &world);
    }

    OpenGL_StatsEndFrame(internal);

    OpenGL_DrawOverlay(r, &frame->retained_ui, frame->width, frame->height);
    OpenGL_DrawOverlay(r, &frame->immediate_ui, frame->width, frame->height);

    if (out_result)
    {
        out_result->probe_result_count = OpenGL_GetProbeResults(r, out_result->probe_results, RENDER_FRAME_MAX_PROBES);
        OpenGL_GetStats(r, &out_result->stats);
    }

    OpenGL_Present(r);
}