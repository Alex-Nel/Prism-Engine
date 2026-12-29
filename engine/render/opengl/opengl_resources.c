#include "opengl_internal.h"





// Uploads vertex and index data to the GPU and returns a handle
static MeshHandle OpenGL_CreateStaticMesh(Renderer* r, const Vertex3D* vertices, uint32_t vertex_count, const uint32_t* indices,  uint32_t index_count)
{
    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;

    // Find an empty slot
    // TODO: use a free-list for O(1) allocation
    uint32_t id = 0;
    for (uint32_t i = 1; i < MAX_RESOURCES; i++)
    {
        if (!internal->mesh_pool[i].active)
        {
            id = i;
            break;
        }
    }

    // Return 0 if pool is full
    if (id == 0) return (MeshHandle){0};

    GLMesh* mesh = &internal->mesh_pool[id];
    mesh->active = true;
    mesh->index_count = index_count;
    mesh->max_vertices = vertex_count;
    mesh->max_indices = index_count;
    mesh->is_dynamic = false;
    mesh->is_skinned = false;

    float max_dist_sq = 0.0f;
    for (uint32_t i = 0; i < vertex_count; i++)
    {
        float x = vertices[i].position.x;
        float y = vertices[i].position.y;
        float z = vertices[i].position.z;
        
        float dist_sq = (x * x) + (y * y) + (z * z);
        
        if (dist_sq > max_dist_sq)
            max_dist_sq = dist_sq;
    }

    mesh->bounding_radius = sqrt(max_dist_sq);

    // Generate OpenGL buffers
    glGenVertexArrays(1, &mesh->vao);
    glGenBuffers(1, &mesh->vbo);
    glGenBuffers(1, &mesh->ebo);
    glBindVertexArray(mesh->vao);

    // Upload Vertex Data
    glBindBuffer(GL_ARRAY_BUFFER, mesh->vbo);
    glBufferData(GL_ARRAY_BUFFER, vertex_count * sizeof(Vertex3D), vertices, GL_STATIC_DRAW);

    // Upload Index Data
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh->ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, index_count * sizeof(uint32_t), indices, GL_STATIC_DRAW);

    // --- Define Vertex Attributes ---

    // Position (Vector3)
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, position));
    glEnableVertexAttribArray(0);

    // Normal (Vector3)
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, normal));
    glEnableVertexAttribArray(1);
    
    // UV (Vector2)
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, uv));
    glEnableVertexAttribArray(2);
    
    // Tangent (Vector3)
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, tangent));
    glEnableVertexAttribArray(3);

    glBindVertexArray(0); // Unbind to prevent accidental modifications

    return (MeshHandle){id};
}





// Removes a mesh from the GPU
void OpenGL_DestroyMesh(Renderer* r, MeshHandle mesh)
{
    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;

    // Validate the handle to prevent segfaults
    if (mesh.id == 0 || mesh.id >= MAX_RESOURCES)
        return;

    GLMesh* gl_mesh = &internal->mesh_pool[mesh.id];
    
    // Only delete if the slot is actually in use
    if (gl_mesh->active)
    {
        // Tell OpenGL to free the GPU memory
        glDeleteVertexArrays(1, &gl_mesh->vao);
        glDeleteBuffers(1, &gl_mesh->vbo);
        glDeleteBuffers(1, &gl_mesh->ebo);
        
        // Mark the slot as free so Render_CreateMesh can reuse this ID later
        gl_mesh->active = false;
    }
}










// Uploads pixels in uint8_t format to the renderer to make a texture. Returns a handle
static TextureHandle OpenGL_CreateTexture2DU8(Renderer* r, const uint8_t* pixels, uint32_t width, uint32_t height, uint32_t channels, RenderTextureFilter min_filter, RenderTextureFilter mag_filter)
{
    if (!pixels || width == 0 || height == 0 || channels == 0)
        return (TextureHandle){0};

    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;

    GLuint texture_id;
    glGenTextures(1, &texture_id);
    glBindTexture(GL_TEXTURE_2D, texture_id);

    // Texture wrapping parameters (Repeat the image if UVs go past 1.0)
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);	
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    
    bool use_default_mipmaps = min_filter == RENDER_FILTER_DEFAULT && (width > 1 || height > 1);
    GLint gl_min_filter = GL_LINEAR;

    if (min_filter == RENDER_FILTER_NEAREST || (min_filter == RENDER_FILTER_DEFAULT && !use_default_mipmaps))
        gl_min_filter = GL_NEAREST;
    else if (use_default_mipmaps)
        gl_min_filter = GL_LINEAR_MIPMAP_LINEAR;

    GLint gl_mag_filter = mag_filter == RENDER_FILTER_NEAREST ? GL_NEAREST : GL_LINEAR;
    if (mag_filter == RENDER_FILTER_DEFAULT && width == 1 && height == 1)
        gl_mag_filter = GL_NEAREST;

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, gl_min_filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, gl_mag_filter);

    // Determine color format based on channels
    GLenum format = GL_RGBA;
    GLenum internal_format = GL_RGBA;
    if (channels == 1)
    {
        internal_format = GL_RED;
        format = GL_RED;
    }
    else if (channels == 2)
    {
        internal_format = GL_RG;
        format = GL_RG;
    }
    else if (channels == 3)
    {
        internal_format = GL_RGB;
        format = GL_RGB;
    }
    else if (channels == 4)
    {
        internal_format = GL_RGBA;
        format = GL_RGBA;
    }

    // Set unpack alignment to 1 byte so tight rows from stbi_load (especially 3-channel RGB or 1-channel RED) do not overflow bounds
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, internal_format, width, height, 0, format, GL_UNSIGNED_BYTE, pixels);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

    
    if (use_default_mipmaps)
        glGenerateMipmap(GL_TEXTURE_2D); 


    // Add openGL ID to the texture pool
    for (uint32_t i = 1; i < MAX_RESOURCES; i++)
    {
        if (!internal->texture_pool[i].active)
        {    
            // Store the raw OpenGL ID inside the pool
            internal->texture_pool[i].id = texture_id;
            internal->texture_pool[i].active = true;
            
            // Return the pool index
            return (TextureHandle){ i }; 
        }
    }

    // Fall back if no more texture slots
    glDeleteTextures(1, &texture_id);

    return (TextureHandle){ 0 };
}





// Uploads float HDR pixels to a texture
static TextureHandle OpenGL_CreateTextureHDR(Renderer* r, const float* pixels, uint32_t width, uint32_t height, uint32_t channels)
{
    if (!pixels || width == 0 || height == 0 || channels == 0)
        return (TextureHandle){0};

    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;

    GLuint texture_id;
    glGenTextures(1, &texture_id);
    glBindTexture(GL_TEXTURE_2D, texture_id);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);    
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    GLenum format = GL_RGB;
    GLenum internal_format = GL_RGB16F;
    if (channels == 4)
    {
        format = GL_RGBA;
        internal_format = GL_RGBA16F;
    }

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, internal_format, width, height, 0, format, GL_FLOAT, pixels);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

    for (uint32_t i = 1; i < MAX_RESOURCES; i++)
    {
        if (!internal->texture_pool[i].active)
        {    
            internal->texture_pool[i].id = texture_id;
            internal->texture_pool[i].active = true;
            return (TextureHandle){ i }; 
        }
    }

    glDeleteTextures(1, &texture_id);

    return (TextureHandle){ 0 };
}





// Removes a texture from the GPU
void OpenGL_DestroyTexture(Renderer* r, TextureHandle texture)
{
    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;

    // Validate the handle to prevent segfaults
    if (texture.id == 0 || texture.id >= MAX_RESOURCES)
        return;

    GLTexture* tex = &internal->texture_pool[texture.id];

    // Only delete if the slot is actually in use
    if (tex->active)
    {
        // Tell OpenGL to free the GPU memory
        glDeleteTextures(1, &tex->id);

        // Mark the slot as free so Render_CreateMesh can reuse this ID later
        tex->active = false;
    }
}










// Allocates a new slot for a environment map
static uint32_t OpenGL_AllocEnvMapSlot(OpenGL_Backend* internal)
{
    for (uint32_t i = 1; i < MAX_RESOURCES; i++)
    {
        if (!internal->env_map_pool[i].active)
            return i;
    }
    
    return 0;
}










// Frees a texture from the internal pool
static void OpenGL_FreeOwnedTexture(OpenGL_Backend* internal, TextureHandle handle)
{
    if (handle.id == 0 || handle.id >= MAX_RESOURCES)
        return;

    GLTexture* tex = &internal->texture_pool[handle.id];
    if (!tex->active)
        return;
    
    if (tex->id != 0)
        glDeleteTextures(1, &tex->id);
    
    tex->id = 0;
    tex->active = false;
}










// Destroys an environment map from internal pool
void OpenGL_DestroyEnvMapInternal(OpenGL_Backend* internal, EnvironmentMapHandle handle)
{
    GLEnvironmentMap* env = OpenGL_GetEnvMap(internal, handle);
    if (!env)
        return;

    if (env->owns_skybox)
        OpenGL_FreeOwnedTexture(internal, env->skybox);
    
    if (env->owns_irradiance)
        OpenGL_FreeOwnedTexture(internal, env->irradiance);
    
    if (env->owns_prefilter)
        OpenGL_FreeOwnedTexture(internal, env->prefilter);
    
    if (env->owns_brdf_lut)
        OpenGL_FreeOwnedTexture(internal, env->brdf_lut);
    
    memset(env, 0, sizeof(*env));
}










// Destorys an environment map from its handle
void OpenGL_DestroyEnvironmentMap(Renderer* r, EnvironmentMapHandle handle)
{
    if (!r || !r->backend_internal_data)
        return;
    OpenGL_DestroyEnvMapInternal((OpenGL_Backend*)r->backend_internal_data, handle);
}










// Creates a GPU environment map: full IBL from HDR, or a skybox-only wrap of an existing cubemap.
EnvironmentMapHandle OpenGL_CreateEnvironmentMap(Renderer* r, const RenderEnvironmentMapDesc* desc)
{
    EnvironmentMapHandle invalid = {0};
    if (!r || !desc)
        return invalid;

    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;

    uint32_t env_id = OpenGL_AllocEnvMapSlot(internal);
    if (env_id == 0)
        return invalid;

    GLEnvironmentMap* slot = &internal->env_map_pool[env_id];
    memset(slot, 0, sizeof(*slot));
    slot->active = true;

    if (!desc->hdr_pixels)
    {
        if (desc->skybox.id == 0)
        {
            slot->active = false;
            return invalid;
        }
        slot->skybox = desc->skybox;
        slot->has_ibl = false;
        slot->owns_skybox = false;
        return (EnvironmentMapHandle){env_id};
    }

    const float* hdr_pixels = desc->hdr_pixels;
    uint32_t width = desc->width;
    uint32_t height = desc->height;
    
    if (width == 0 || height == 0)
    {
        slot->active = false;
        return invalid;
    }

    TextureHandle hdr_tex = OpenGL_CreateTextureHDR(r, hdr_pixels, width, height, 3);
    if (hdr_tex.id == 0)
    {
        slot->active = false;
        return invalid;
    }
    
    // We need 4 handles from the pool for skybox, irradiance, prefilter, brdf
    uint32_t ids[4] = {0,0,0,0};
    int found = 0;
    for (uint32_t i = 1; i < MAX_RESOURCES && found < 4; i++)
    {
        if (!internal->texture_pool[i].active)
        {
            ids[found++] = i;
            internal->texture_pool[i].active = true; // Mark to reserve
        }
    }

    if (found < 4)
    {
        OpenGL_DestroyTexture(r, hdr_tex);

        for (int i = 0; i < found; i++)
            internal->texture_pool[ids[i]].active = false;
        
        slot->active = false;
        return invalid;
    }
    
    slot->skybox = (TextureHandle){ids[0]};
    slot->irradiance = (TextureHandle){ids[1]};
    slot->prefilter = (TextureHandle){ids[2]};
    slot->brdf_lut = (TextureHandle){ids[3]};
    slot->has_ibl = true;
    slot->owns_skybox = true;
    slot->owns_irradiance = true;
    slot->owns_prefilter = true;
    slot->owns_brdf_lut = true;

    // Matrices for the 6 cube faces
    Matrix4 captureProjection = OpenGL_ProjectionToGL(Matrix4Perspective(90.0f * (3.14159265359f / 180.0f), 1.0f, 0.1f, 10.0f));
    Matrix4 captureViews[] = {
       Matrix4LookAt((Vector3){0,0,0}, (Vector3){ 1, 0, 0}, (Vector3){0,-1, 0}),
       Matrix4LookAt((Vector3){0,0,0}, (Vector3){-1, 0, 0}, (Vector3){0,-1, 0}),
       Matrix4LookAt((Vector3){0,0,0}, (Vector3){ 0, 1, 0}, (Vector3){0, 0, 1}),
       Matrix4LookAt((Vector3){0,0,0}, (Vector3){ 0,-1, 0}, (Vector3){0, 0,-1}),
       Matrix4LookAt((Vector3){0,0,0}, (Vector3){ 0, 0, 1}, (Vector3){0,-1, 0}),
       Matrix4LookAt((Vector3){0,0,0}, (Vector3){ 0, 0,-1}, (Vector3){0,-1, 0})
    };
    
    GLuint envCubemap, irradianceMap, prefilterMap, brdfLUTTexture;
    


    // 1. Generate Env Cubemap
    glGenTextures(1, &envCubemap);
    glBindTexture(GL_TEXTURE_CUBE_MAP, envCubemap);
    for (unsigned int i = 0; i < 6; i++)
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB16F, 512, 512, 0, GL_RGB, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); 
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    
    // Convert HDR to Cubemap
    GLuint prog = internal->shader_pool[internal->ibl.equirectangular_to_cubemap.id].program;
    glUseProgram(prog);
    glActiveTexture(GL_TEXTURE0 + OPENGL_TEX_SLOT_ALBEDO);
    glBindTexture(GL_TEXTURE_2D, internal->texture_pool[hdr_tex.id].id);
    
    glViewport(0, 0, 512, 512);
    glBindFramebuffer(GL_FRAMEBUFFER, internal->ibl.capture_fbo);
    // The same capture renderbuffer is reused by local-probe prefilter mips, whose final pass leaves it at 8x8.
    // Restore matching 512x512 depth storage before attaching HDR cubemap faces or the framebuffer is incomplete.
    glBindRenderbuffer(GL_RENDERBUFFER, internal->ibl.capture_rbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, 512, 512);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, internal->ibl.capture_rbo);
    glDrawBuffer(GL_COLOR_ATTACHMENT0);

    GLSL_IBLPassBlock ibl_block = {0};
    ibl_block.projection = captureProjection;

    for (unsigned int i = 0; i < 6; i++)
    {
        ibl_block.view = captureViews[i];
        OpenGL_UploadUBO(internal, OPENGL_UBO_PASS, &ibl_block, sizeof(ibl_block));
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, envCubemap, 0);

        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        {
            OpenGL_LogError(internal, "ERROR: HDR cubemap capture framebuffer is incomplete on face %u", i);
            break;
        }
        
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        
        glBindVertexArray(internal->skybox.vao);
        glDrawArrays(GL_TRIANGLES, 0, 36);
        glBindVertexArray(0);
    }
    
    glBindTexture(GL_TEXTURE_CUBE_MAP, envCubemap);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);



    // 2. Generate Irradiance Map
    glGenTextures(1, &irradianceMap);
    glBindTexture(GL_TEXTURE_CUBE_MAP, irradianceMap);
    for (unsigned int i = 0; i < 6; i++)
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB16F, 32, 32, 0, GL_RGB, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glBindFramebuffer(GL_FRAMEBUFFER, internal->ibl.capture_fbo);
    glBindRenderbuffer(GL_RENDERBUFFER, internal->ibl.capture_rbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, 32, 32);
    
    prog = internal->shader_pool[internal->ibl.irradiance_convolution.id].program;
    glUseProgram(prog);
    glActiveTexture(GL_TEXTURE0 + OPENGL_TEX_SLOT_ALBEDO);
    glBindTexture(GL_TEXTURE_CUBE_MAP, envCubemap);

    glViewport(0, 0, 32, 32);
    for (unsigned int i = 0; i < 6; i++)
    {
        ibl_block.view = captureViews[i];
        OpenGL_UploadUBO(internal, OPENGL_UBO_PASS, &ibl_block, sizeof(ibl_block));
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, irradianceMap, 0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glBindVertexArray(internal->skybox.vao);
        glDrawArrays(GL_TRIANGLES, 0, 36);
        glBindVertexArray(0);
    }



    // 3. Generate Prefilter Map
    glGenTextures(1, &prefilterMap);
    glBindTexture(GL_TEXTURE_CUBE_MAP, prefilterMap);
    for (unsigned int i = 0; i < 6; i++)
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB16F, 128, 128, 0, GL_RGB, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); 
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);

    prog = internal->shader_pool[internal->ibl.prefilter.id].program;
    glUseProgram(prog);
    glActiveTexture(GL_TEXTURE0 + OPENGL_TEX_SLOT_ALBEDO);
    glBindTexture(GL_TEXTURE_CUBE_MAP, envCubemap);

    unsigned int maxMipLevels = 5;
    for (unsigned int mip = 0; mip < maxMipLevels; mip++)
    {
        unsigned int mipWidth  = 128 >> mip;
        unsigned int mipHeight = 128 >> mip;

        glBindRenderbuffer(GL_RENDERBUFFER, internal->ibl.capture_rbo);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, mipWidth, mipHeight);
        glViewport(0, 0, mipWidth, mipHeight);

        ibl_block.params[0] = (float)mip / (float)(maxMipLevels - 1);
        for (unsigned int i = 0; i < 6; i++)
        {
            ibl_block.view = captureViews[i];
            OpenGL_UploadUBO(internal, OPENGL_UBO_PASS, &ibl_block, sizeof(ibl_block));
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, prefilterMap, mip);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

            glBindVertexArray(internal->skybox.vao);
            glDrawArrays(GL_TRIANGLES, 0, 36);
            glBindVertexArray(0);
        }
    }



    // 4. Generate BRDF LUT
    glGenTextures(1, &brdfLUTTexture);
    glBindTexture(GL_TEXTURE_2D, brdfLUTTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, 512, 512, 0, GL_RG, GL_FLOAT, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glBindFramebuffer(GL_FRAMEBUFFER, internal->ibl.capture_fbo);
    glBindRenderbuffer(GL_RENDERBUFFER, internal->ibl.capture_rbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, 512, 512);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, brdfLUTTexture, 0);
    
    glViewport(0, 0, 512, 512);
    prog = internal->shader_pool[internal->ibl.brdf.id].program;
    glUseProgram(prog);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glBindVertexArray(internal->quad_vao);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    
    // Cleanup temporary HDR texture as it's no longer needed, everything is in the cubemaps
    OpenGL_DestroyTexture(r, hdr_tex);
    
    internal->texture_pool[slot->skybox.id].id = envCubemap;
    internal->texture_pool[slot->irradiance.id].id = irradianceMap;
    internal->texture_pool[slot->prefilter.id].id = prefilterMap;
    internal->texture_pool[slot->brdf_lut.id].id = brdfLUTTexture;
    
    // Set viewport back
    OpenGL_Resize(r, internal->state.window_width, internal->state.window_height);

    return (EnvironmentMapHandle){env_id};
}











// Hashes a uniform name for the per-program location cache.
static uint32_t OpenGL_HashUniformName(const char* name)
{
    uint32_t hash = 2166136261u;
    while (*name)
    {
        hash ^= (uint8_t)*name++;
        hash *= 16777619u;
    }
    return hash;
}





// Rebuilds a shader's open-addressed uniform table at a larger power-of-two size.
static bool OpenGL_ReserveUniformCache(GLUniformCache* cache, uint32_t new_capacity)
{
    GLUniformCacheEntry* new_entries = (GLUniformCacheEntry*)calloc(new_capacity, sizeof(GLUniformCacheEntry));
    if (!new_entries)
        return false;

    for (uint32_t i = 0; i < cache->capacity; i++)
    {
        GLUniformCacheEntry entry = cache->entries[i];
        if (!entry.name)
            continue;
    
        uint32_t slot = entry.hash & (new_capacity - 1);
        while (new_entries[slot].name)
            slot = (slot + 1) & (new_capacity - 1);
    
        new_entries[slot] = entry;
    }
    
    free(cache->entries);
    cache->entries = new_entries;
    cache->capacity = new_capacity;
    
    return true;
}





// Releases every copied uniform name owned by a shader.
static void OpenGL_ClearUniformCache(GLUniformCache* cache)
{
    if (!cache)
        return;

    for (uint32_t i = 0; i < cache->capacity; i++)
        free(cache->entries[i].name);
    
    free(cache->entries);
    memset(cache, 0, sizeof(*cache));
}





// Returns a cached uniform location, including cached -1 results for absent uniforms.
GLint OpenGL_GetCachedUniformLocation(OpenGL_Backend* internal, GLuint program, const char* name)
{
    if (!internal || program == 0 || !name)
        return -1;

    GLShader* shader = internal->last_uniform_shader;
    if (!shader || !shader->active || shader->program != program)
    {
        shader = NULL;
        
        for (uint32_t i = 1; i <= internal->shader_high_watermark; i++)
        {
            GLShader* candidate = &internal->shader_pool[i];
            if (candidate->active && candidate->program == program)
            {
                shader = candidate;
                break;
            }
        }

        internal->last_uniform_shader = shader;
    }


    // Programs not owned by the renderer are uncommon, but remain supported.
    if (!shader)
        return glGetUniformLocation(program, name);
    
    GLUniformCache* cache = &shader->uniforms;
    uint32_t hash = OpenGL_HashUniformName(name);
    
    if (cache->capacity == 0 && !OpenGL_ReserveUniformCache(cache, 32))
        return glGetUniformLocation(program, name);
    
    uint32_t slot = hash & (cache->capacity - 1);
    while (cache->entries[slot].name)
    {
        GLUniformCacheEntry* entry = &cache->entries[slot];
        if (entry->hash == hash && strcmp(entry->name, name) == 0)
            return entry->location;
        
        slot = (slot + 1) & (cache->capacity - 1);
    }

    if ((cache->count + 1) * 10 >= cache->capacity * 7)
    {
        if (!OpenGL_ReserveUniformCache(cache, cache->capacity * 2))
            return glGetUniformLocation(program, name);
        
        slot = hash & (cache->capacity - 1);
        while (cache->entries[slot].name)
            slot = (slot + 1) & (cache->capacity - 1);
    }

    GLint location = glGetUniformLocation(program, name);
    size_t name_length = strlen(name) + 1;
    char* copied_name = (char*)malloc(name_length);
    if (!copied_name)
        return location;

    memcpy(copied_name, name, name_length);
    cache->entries[slot].name = copied_name;
    cache->entries[slot].hash = hash;
    cache->entries[slot].location = location;
    cache->count++;
    
    return location;
}










// Uploads vertex and fragment shaders to the GPU to make a complete shader. Returns a handle
ShaderHandle OpenGL_CreateShader(Renderer* r, const RenderShaderDesc* desc)
{
    if (!r || !desc || !desc->vertex_code || !desc->fragment_code)
        return (ShaderHandle){0};

    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;
    
    if (desc->format != RENDER_SHADER_GLSL_SOURCE)
    {
        OpenGL_LogError(internal, "OpenGL backend only accepts GLSL source shaders.");
        return (ShaderHandle){0};
    }

    const char* vertex_source = (const char*)desc->vertex_code;
    const char* fragment_source = (const char*)desc->fragment_code;
    const GLint vertex_length = desc->vertex_size ? (GLint)desc->vertex_size : 0;
    const GLint fragment_length = desc->fragment_size ? (GLint)desc->fragment_size : 0;
    const GLint* vertex_length_ptr = desc->vertex_size ? &vertex_length : NULL;
    const GLint* fragment_length_ptr = desc->fragment_size ? &fragment_length : NULL;

    // Check if another spot in the pool is available
    uint32_t id = 0;
    for (uint32_t i = 1; i < MAX_RESOURCES; i++)
    {
        if (!internal->shader_pool[i].active)
        {
            id = i;
            break;
        }
    }

    // Returns invalid handle if not
    if (id == 0) return (ShaderHandle){0};

    // TODO: check compile status further
    // Create vertex shader
    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &vertex_source, vertex_length_ptr);
    glCompileShader(vs);

    int success;
    char infoLog[512];
    glGetShaderiv(vs, GL_COMPILE_STATUS, &success);
    
    if (!success)
    {
        glGetShaderInfoLog(vs, 512, NULL, infoLog);
        OpenGL_LogError(internal, "ERROR: Vertex Shader Compilation Failed.\nInfo: %s\n", infoLog);
    }

    // Create fragment shader
    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &fragment_source, fragment_length_ptr);
    glCompileShader(fs);

    glGetShaderiv(fs, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        glGetShaderInfoLog(fs, 512, NULL, infoLog);
        OpenGL_LogError(internal, "ERROR: Fragment Shader Compilation Failed.\nInfo: %s\n", infoLog);
    }

    // Create complete shader
    GLShader* shader = &internal->shader_pool[id];
    memset(shader, 0, sizeof(*shader));
    shader->active = true;
    shader->program = glCreateProgram();
    glAttachShader(shader->program, vs);
    glAttachShader(shader->program, fs);
    glLinkProgram(shader->program);

    glGetProgramiv(shader->program, GL_LINK_STATUS, &success);
    if (!success)
    {
        glGetProgramInfoLog(shader->program, 512, NULL, infoLog);
        OpenGL_LogError(internal, "ERROR: Shader Program Linking Failed.\nInfo: %s\n", infoLog);
    }

    glDeleteShader(vs);
    glDeleteShader(fs);

    if (id > internal->shader_high_watermark)
        internal->shader_high_watermark = id;

    return (ShaderHandle){id};
}





// Binds standardized std140 UBO block slots and migrated sampler texture units once after linking
void OpenGL_BindShaderSlots(GLuint program)
{
    static const struct { const char* name; GLuint slot; } k_ubos[] = {
        { "FrameBlock",    OPENGL_UBO_FRAME    },
        { "DrawBlock",     OPENGL_UBO_DRAW     },
        { "MaterialBlock", OPENGL_UBO_MATERIAL },
        { "LightingBlock", OPENGL_UBO_LIGHTING },
        { "SkinBlock",     OPENGL_UBO_SKIN     },
        { "PassBlock",     OPENGL_UBO_PASS     }
    };

    for (size_t i = 0; i < sizeof(k_ubos) / sizeof(k_ubos[0]); i++)
    {
        GLuint idx = glGetUniformBlockIndex(program, k_ubos[i].name);
        if (idx != GL_INVALID_INDEX)
            glUniformBlockBinding(program, idx, k_ubos[i].slot);
    }

    // Bind standardized samplers across all passes
    static const struct { const char* name; GLint slot; } k_samplers[] = {
        { "Texture",                OPENGL_TEX_SLOT_ALBEDO           },
        { "u_Skybox",               OPENGL_TEX_SLOT_ALBEDO           },
        { "equirectangularMap",     OPENGL_TEX_SLOT_ALBEDO           },
        { "environmentMap",         OPENGL_TEX_SLOT_ALBEDO           },
        { "ssaoInput",              OPENGL_TEX_SLOT_ALBEDO           },
        { "hdrLightingMap",         OPENGL_TEX_SLOT_ALBEDO           },
        { "u_Material.albedoMap",   OPENGL_TEX_SLOT_ALBEDO           },
        { "u_Material.normalMap",   OPENGL_TEX_SLOT_NORMAL           },
        { "u_Material.metallicMap", OPENGL_TEX_SLOT_METALLIC         },
        { "u_Material.roughnessMap",OPENGL_TEX_SLOT_ROUGHNESS        },
        { "u_Material.aoMap",       OPENGL_TEX_SLOT_AO               },
        { "gPosition",              OPENGL_TEX_SLOT_NORMAL           },
        { "gNormal",                OPENGL_TEX_SLOT_METALLIC         },
        { "gAlbedoSpec",            OPENGL_TEX_SLOT_ROUGHNESS        },
        { "texNoise",               OPENGL_TEX_SLOT_AO               },
        { "ssaoMap",                OPENGL_TEX_SLOT_EMISSIVE         },
        { "shadowMap",              OPENGL_TEX_SLOT_SHADOW_DIR       },
        { "spotShadowMap",          OPENGL_TEX_SLOT_SHADOW_SPOT      },
        { "pointShadowMap",         OPENGL_TEX_SLOT_SHADOW_POINT     },
        { "irradianceMap",          OPENGL_TEX_SLOT_IBL_IRRADIANCE   },
        { "globalIrradianceMap",    OPENGL_TEX_SLOT_IBL_IRRADIANCE   },
        { "prefilterMap",           OPENGL_TEX_SLOT_IBL_PREFILTER    },
        { "globalPrefilterMap",     OPENGL_TEX_SLOT_IBL_PREFILTER    },
        { "brdfLUT",                OPENGL_TEX_SLOT_IBL_BRDF_LUT     },
        { "localIrradianceMap",     OPENGL_TEX_SLOT_PROBE_IRRADIANCE },
        { "localPrefilterMap",      OPENGL_TEX_SLOT_PROBE_PREFILTER  }
    };

    GLint prev_program = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &prev_program);
    glUseProgram(program);
    
    for (size_t i = 0; i < sizeof(k_samplers) / sizeof(k_samplers[0]); i++)
    {
        GLint loc = glGetUniformLocation(program, k_samplers[i].name);
        if (loc != -1)
            glUniform1i(loc, k_samplers[i].slot);
    }
    
    glUseProgram((GLuint)prev_program);
}





// Uploads data into a standardized UBO slot (orphans previous storage to avoid pipeline stalls)
void OpenGL_UploadUBO(OpenGL_Backend* internal, OpenGL_UBOSlot slot, const void* data, size_t size)
{
    if (!internal || !data || size == 0 || slot >= OPENGL_UBO_COUNT)
        return;

    glBindBuffer(GL_UNIFORM_BUFFER, internal->ubos[slot]);
    glBufferData(GL_UNIFORM_BUFFER, (GLsizeiptr)size, NULL, GL_DYNAMIC_DRAW);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, (GLsizeiptr)size, data);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}





// Helper function to compile an internal engine shader from raw source code strings
ShaderHandle OpenGL_CompileInternalShader(OpenGL_Backend* internal, const char* name, const char* vertex_src, const char* geom_src, const char* fragment_src)
{
    // Find a free slot in the backend's shader pool
    uint32_t slot = 0;
    for (uint32_t i = 1; i < MAX_RESOURCES; i++)
    {
        if (!internal->shader_pool[i].active)
        {
            slot = i;
            break;
        }
    }
    
    if (slot == 0)
    {
        OpenGL_LogError(internal, "ERROR: Failed to allocate internal shader: %s (Pool full)", name);
        return (ShaderHandle){0};
    }

    int success;
    char infoLog[1024];

    // Compile Vertex Shader
    GLuint vertex = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vertex, 1, &vertex_src, NULL);
    glCompileShader(vertex);
    
    glGetShaderiv(vertex, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        glGetShaderInfoLog(vertex, 1024, NULL, infoLog);
        OpenGL_LogError(internal, "ERROR: Internal Vertex Shader Compilation Failed (%s):\n%s", name, infoLog);
    }

    GLuint geometry = 0;
    if (geom_src != NULL)
    {
        geometry = glCreateShader(GL_GEOMETRY_SHADER);
        glShaderSource(geometry, 1, &geom_src, NULL);
        glCompileShader(geometry);
        
        glGetShaderiv(geometry, GL_COMPILE_STATUS, &success);
        if (!success)
        {
            glGetShaderInfoLog(geometry, 1024, NULL, infoLog);
            OpenGL_LogError(internal, "ERROR: Internal Geometry Shader Compilation Failed (%s):\n%s", name, infoLog);
        }
    }

    // Compile Fragment Shader
    GLuint fragment = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fragment, 1, &fragment_src, NULL);
    glCompileShader(fragment);
    
    glGetShaderiv(fragment, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        glGetShaderInfoLog(fragment, 1024, NULL, infoLog);
        OpenGL_LogError(internal, "ERROR: Internal Fragment Shader Compilation Failed (%s):\n%s", name, infoLog);
    }

    // Link Program
    GLuint program = glCreateProgram();
    glAttachShader(program, vertex);
    if (geometry != 0)
        glAttachShader(program, geometry); // Only attach if it exists
    glAttachShader(program, fragment);
    glLinkProgram(program);
    
    glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (!success)
    {
        glGetProgramInfoLog(program, 1024, NULL, infoLog);
        OpenGL_LogError(internal, "ERROR: Internal Shader Linking Failed (%s):\n%s", name, infoLog);
        glDeleteProgram(program);

        // Clean up shaders
        glDeleteShader(vertex);
        if (geometry != 0) glDeleteShader(geometry);
        glDeleteShader(fragment);

        return (ShaderHandle){0};
    }

    // Cleanup
    glDeleteShader(vertex);
    if (geometry != 0)
        glDeleteShader(geometry);
    glDeleteShader(fragment);

    OpenGL_BindShaderSlots(program);

    // Store in backend
    GLShader* shader = &internal->shader_pool[slot];
    memset(shader, 0, sizeof(*shader));
    shader->program = program;
    shader->active = true;

    if (slot > internal->shader_high_watermark)
        internal->shader_high_watermark = slot;

    return (ShaderHandle){slot};
}





// Removes a shader from the GPU
void OpenGL_DestroyShader(Renderer* r, ShaderHandle shader)
{
    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;

    // Validate the handle to prevent segfaults
    if (shader.id == 0 || shader.id >= MAX_RESOURCES)
        return;

    GLShader* gl_shader = &internal->shader_pool[shader.id];

    // Only delete if the slot is actually in use
    if (gl_shader->active)
    {
        if (internal->last_uniform_shader == gl_shader)
            internal->last_uniform_shader = NULL;

        OpenGL_ClearUniformCache(&gl_shader->uniforms);

        // Tell OpenGL to free the GPU memory
        glDeleteProgram(gl_shader->program);

        // Mark the slot as free so Render_CreateMesh can reuse this ID later
        gl_shader->program = 0;
        gl_shader->active = false;
    }
}










// Fill a GLMaterial with a material descriptor
static void OpenGL_FillMaterial(GLMaterial* mat, const RenderMaterialDesc* desc)
{
    mat->shader = desc->shader;
    mat->albedo = desc->albedo;
    mat->normal = desc->normal;
    mat->metallic = desc->metallic;
    mat->roughness = desc->roughness;
    mat->ao = desc->ao;
    mat->properties = desc->properties;
}





// Creates a material handle based on a descriptor
MaterialHandle OpenGL_CreateMaterial(Renderer* r, const RenderMaterialDesc* desc)
{
    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;
    if (!desc)
        return (MaterialHandle){0};
    
    uint32_t id = 0;
    for (uint32_t i = 1; i < MAX_RESOURCES; i++)
    {
        if (!internal->material_pool[i].active)
        {
            id = i;
            break;
        }
    }

    if (id == 0)
        return (MaterialHandle){0};
    
    GLMaterial* mat = &internal->material_pool[id];
    memset(mat, 0, sizeof(GLMaterial));
    mat->active = true;
    OpenGL_FillMaterial(mat, desc);
    
    return (MaterialHandle){id};
}





// Updates an OpenGL material based on a descriptor
void OpenGL_UpdateMaterial(Renderer* r, MaterialHandle handle, const RenderMaterialDesc* desc)
{
    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;
    if (!desc || handle.id == 0 || handle.id >= MAX_RESOURCES)
        return;

    GLMaterial* mat = &internal->material_pool[handle.id];
    if (!mat->active)
        return;
    
    OpenGL_FillMaterial(mat, desc);
}





// Destroys a material from OpenGL
void OpenGL_DestroyMaterial(Renderer* r, MaterialHandle handle)
{
    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;
    if (handle.id == 0 || handle.id >= MAX_RESOURCES)
        return;
    
    internal->material_pool[handle.id].active = false;
}










// Creates a CubeMap texture. Returns a texture handle
static TextureHandle OpenGL_CreateCubemap(Renderer* r, const uint8_t* right, const uint8_t* left, const uint8_t* top, const uint8_t* bottom, const uint8_t* front, const uint8_t* back, uint32_t width, uint32_t height, uint32_t channels)
{
    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;
    
    // Find free texture slot in pool
    uint32_t id = 0;
    for (uint32_t i = 1; i < MAX_RESOURCES; i++)
    {
        if (!internal->texture_pool[i].active)
        {
            id = i; break;
        }
    }

    if (id == 0)
        return (TextureHandle){0};

    uint32_t gl_tex;
    glGenTextures(1, &gl_tex);
    glBindTexture(GL_TEXTURE_CUBE_MAP, gl_tex);

    const uint8_t* faces[6] = { right, left, top, bottom, front, back };
    
    
    // Determine color format based on channels
    GLenum format = GL_RGBA;
    GLenum internal_format = GL_RGBA;
    if (channels == 1) { internal_format = GL_RED; format = GL_RED; }
    else if (channels == 2) { internal_format = GL_RG; format = GL_RG; }
    else if (channels == 3) { internal_format = GL_RGB; format = GL_RGB; }
    else if (channels == 4) { internal_format = GL_RGBA; format = GL_RGBA; }

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (left)   glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X, 0, internal_format, width, height, 0, format, GL_UNSIGNED_BYTE, left);
    if (right)  glTexImage2D(GL_TEXTURE_CUBE_MAP_NEGATIVE_X, 0, internal_format, width, height, 0, format, GL_UNSIGNED_BYTE, right);
    if (bottom) glTexImage2D(GL_TEXTURE_CUBE_MAP_NEGATIVE_Y, 0, internal_format, width, height, 0, format, GL_UNSIGNED_BYTE, bottom);
    if (back)   glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_Z, 0, internal_format, width, height, 0, format, GL_UNSIGNED_BYTE, back);
    if (front)  glTexImage2D(GL_TEXTURE_CUBE_MAP_NEGATIVE_Z, 0, internal_format, width, height, 0, format, GL_UNSIGNED_BYTE, front);


    // Fix for the top being rotated CCW
    if (top)
    {
        uint8_t* rotated_top = OpenGL_RotatePixels90CCW(top, width, height, channels);
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_Y, 0, internal_format, width, height, 0, format, GL_UNSIGNED_BYTE, rotated_top);

        free(rotated_top);
    }

    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    internal->texture_pool[id].id = gl_tex;
    internal->texture_pool[id].active = true;

    return (TextureHandle){id};
}










// Uploads vertex and index data to the GPU and returns a handle
static MeshHandle OpenGL_CreateSkinnedMesh(Renderer* r, const Vertex3DSkinned* vertices, uint32_t vertex_count, const uint32_t* indices,  uint32_t index_count)
{
    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;

    // Find an empty slot
    // TODO: use a free-list for O(1) allocation
    uint32_t id = 0;
    for (uint32_t i = 1; i < MAX_RESOURCES; i++)
    {
        if (!internal->mesh_pool[i].active)
        {
            id = i;
            break;
        }
    }

    // Return 0 if pool is full
    if (id == 0) return (MeshHandle){0};

    GLMesh* mesh = &internal->mesh_pool[id];
    mesh->active = true;
    mesh->index_count = index_count;
    mesh->max_vertices = vertex_count;
    mesh->max_indices = index_count;
    mesh->is_dynamic = false;
    mesh->is_skinned = true;

    float max_dist_sq = 0.0f;
    for (uint32_t i = 0; i < vertex_count; i++)
    {
        float x = vertices[i].position.x;
        float y = vertices[i].position.y;
        float z = vertices[i].position.z;
        
        float dist_sq = (x * x) + (y * y) + (z * z);
        
        if (dist_sq > max_dist_sq)
            max_dist_sq = dist_sq;
    }

    mesh->bounding_radius = sqrt(max_dist_sq);

    // Generate OpenGL buffers
    glGenVertexArrays(1, &mesh->vao);
    glGenBuffers(1, &mesh->vbo);
    glGenBuffers(1, &mesh->ebo);
    glBindVertexArray(mesh->vao);

    // Upload Vertex Data
    glBindBuffer(GL_ARRAY_BUFFER, mesh->vbo);
    glBufferData(GL_ARRAY_BUFFER, vertex_count * sizeof(Vertex3DSkinned), vertices, GL_STATIC_DRAW);

    // Upload Index Data
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh->ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, index_count * sizeof(uint32_t), indices, GL_STATIC_DRAW);

    // Define Vertex Attributes
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3DSkinned), (void*)offsetof(Vertex3DSkinned, position));
    
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3DSkinned), (void*)offsetof(Vertex3DSkinned, normal));
    
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex3DSkinned), (void*)offsetof(Vertex3DSkinned, uv));

    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3DSkinned), (void*)offsetof(Vertex3DSkinned, tangent));

    glEnableVertexAttribArray(4);
    glVertexAttribIPointer(4, MAX_BONE_INFLUENCE, GL_INT, sizeof(Vertex3DSkinned), (void*)offsetof(Vertex3DSkinned, bone_ids));
    
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5, MAX_BONE_INFLUENCE, GL_FLOAT, GL_FALSE, sizeof(Vertex3DSkinned), (void*)offsetof(Vertex3DSkinned, bone_weights));


    glBindVertexArray(0); // Unbind to prevent accidental modifications

    return (MeshHandle){id};
}










// Creates a dynamic mesh. Returns a mesh handle
static MeshHandle OpenGL_CreateDynamicMesh(Renderer* r, uint32_t max_vertices, uint32_t max_indices)
{
    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;

    // Find an empty slot
    uint32_t id = 0;
    for (uint32_t i = 1; i < MAX_RESOURCES; i++)
    {
        if (!internal->mesh_pool[i].active)
        {
            id = i;
            break;
        }
    }

    if (id == 0)
        return (MeshHandle){0};

    
    GLMesh* mesh = &internal->mesh_pool[id];
    mesh->active = true;
    mesh->index_count = 0;
    mesh->max_vertices = max_vertices;
    mesh->max_indices = max_indices;
    mesh->is_dynamic = true;
    mesh->is_skinned = false;
    
    glGenVertexArrays(1, &mesh->vao);
    glGenBuffers(1, &mesh->vbo);
    glGenBuffers(1, &mesh->ebo);
    glBindVertexArray(mesh->vao);

    // Allocate empty vertex data with GL_DYNAMIC_DRAW
    glBindBuffer(GL_ARRAY_BUFFER, mesh->vbo);
    glBufferData(GL_ARRAY_BUFFER, max_vertices * sizeof(Vertex3D), NULL, GL_DYNAMIC_DRAW);

    // Allocate empty index data with GL_DYNAMIC_DRAW
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh->ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, max_indices * sizeof(uint32_t), NULL, GL_DYNAMIC_DRAW);

    // --- Define Vertex Attributes ---

    // Position
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, position));
    
    // Normal
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, normal));
    
    // UV
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, uv));

    // Tangent
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, tangent));

    glBindVertexArray(0);
    
    return (MeshHandle){id};
}










// Quickly overwrites the existing GPU memory with new vertex data
static void OpenGL_UpdateDynamicMesh(Renderer* r, MeshHandle handle, Vertex3D* vertices, uint32_t vertex_count, uint32_t* indices, uint32_t index_count)
{
    if (handle.id == 0 || handle.id >= MAX_RESOURCES)
        return;

    if (vertex_count == 0 || index_count == 0)
        return;

    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;
    GLMesh* mesh = &internal->mesh_pool[handle.id];

    if (!mesh->active)
        return;

    mesh->index_count = index_count;

    // Overwrite the buffers
    glBindVertexArray(mesh->vao);

    // Vertex Buffer: reallocate if larger than max_vertices
    glBindBuffer(GL_ARRAY_BUFFER, mesh->vbo);
    if (vertex_count > mesh->max_vertices)
    {
        glBufferData(GL_ARRAY_BUFFER, vertex_count * sizeof(Vertex3D), vertices, GL_DYNAMIC_DRAW);
        mesh->max_vertices = vertex_count;
    }
    else
    {
        glBufferSubData(GL_ARRAY_BUFFER, 0, vertex_count * sizeof(Vertex3D), vertices);
    }


    // Index Buffer: reallocate if larger than max_indices
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh->ebo);
    if (index_count > mesh->max_indices)
    {
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, index_count * sizeof(uint32_t), indices, GL_DYNAMIC_DRAW);
        mesh->max_indices = index_count;
    }
    else
    {
        glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, index_count * sizeof(uint32_t), indices);
    }

    glBindVertexArray(0);
}










// Overwrites the GPU memory with new vertex data
static void OpenGL_UpdateStaticMesh(Renderer* r, MeshHandle handle, Vertex3D* vertices, uint32_t vertex_count, uint32_t* indices, uint32_t index_count)
{
    if (handle.id == 0 || handle.id >= MAX_RESOURCES)
        return;

    if (vertex_count == 0 || index_count == 0)
        return;

    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;
    GLMesh* mesh = &internal->mesh_pool[handle.id];

    if (!mesh->active)
        return;

    mesh->index_count = index_count;
    mesh->max_vertices = vertex_count;
    mesh->max_indices = index_count;

    // Overwrite the buffers
    glBindVertexArray(mesh->vao);

    // Vertex Buffer
    glBindBuffer(GL_ARRAY_BUFFER, mesh->vbo);
    glBufferData(GL_ARRAY_BUFFER, vertex_count * sizeof(Vertex3D), vertices, GL_STATIC_DRAW);

    // Element Buffer
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh->ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, index_count * sizeof(uint32_t), indices, GL_STATIC_DRAW);

    glBindVertexArray(0);
}










// Return the number of channels based on the format enum
static uint32_t OpenGL_ChannelsFromFormat(RenderPixelFormat format)
{
    switch (format)
    {
        case RENDER_FORMAT_R8: return 1;
        case RENDER_FORMAT_RG8: return 2;
        case RENDER_FORMAT_RGB8: return 3;
        case RENDER_FORMAT_RGBA8: return 4;
        case RENDER_FORMAT_RGB16F: return 3;
        case RENDER_FORMAT_RGBA16F: return 4;
    }
    return 4;
}





// Return whether a pixel format is a float
static bool OpenGL_FormatIsFloat(RenderPixelFormat format)
{
    return format == RENDER_FORMAT_RGB16F || format == RENDER_FORMAT_RGBA16F;
}










// Creates an OpenGL mesh based on a mesh description
MeshHandle OpenGL_CreateMesh(Renderer* r, const RenderMeshDesc* desc)
{
    if (!r || !desc)
        return (MeshHandle){0};

    if (desc->vertex_format == RENDER_VERTEX_SKINNED)
        return OpenGL_CreateSkinnedMesh(r, (const Vertex3DSkinned*)desc->vertices, desc->vertex_count, desc->indices, desc->index_count);
    
    if (desc->usage == RENDER_MESH_DYNAMIC)
    {
        uint32_t max_vertices = desc->max_vertices ? desc->max_vertices : desc->vertex_count;
        uint32_t max_indices = desc->max_indices ? desc->max_indices : desc->index_count;
        return OpenGL_CreateDynamicMesh(r, max_vertices, max_indices);
    }
    
    return OpenGL_CreateStaticMesh(r, (const Vertex3D*)desc->vertices, desc->vertex_count, desc->indices, desc->index_count);
}










// Updates an OpenGL mesh with MeshUpdate information
void OpenGL_UpdateMesh(Renderer* r, MeshHandle handle, const RenderMeshUpdate* update)
{
    if (!r || !update)
        return;
    
    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;
    if (handle.id == 0 || handle.id >= MAX_RESOURCES)
        return;
    
    GLMesh* mesh = &internal->mesh_pool[handle.id];
    if (!mesh->active)
        return;
    
    Vertex3D* vertices = (Vertex3D*)update->vertices;
    uint32_t* indices = (uint32_t*)update->indices;
    
    if (mesh->is_dynamic)
        OpenGL_UpdateDynamicMesh(r, handle, vertices, update->vertex_count, indices, update->index_count);
    else
        OpenGL_UpdateStaticMesh(r, handle, vertices, update->vertex_count, indices, update->index_count);
}










// Creates an OpenGL texture based on a texture description
TextureHandle OpenGL_CreateTexture(Renderer* r, const RenderTextureDesc* desc)
{
    if (!r || !desc || desc->width == 0 || desc->height == 0)
        return (TextureHandle){0};
    
    uint32_t channels = OpenGL_ChannelsFromFormat(desc->format);
    
    if (desc->type == RENDER_TEXTURE_CUBE)
    {
        return OpenGL_CreateCubemap(r,
            (const uint8_t*)desc->cube_faces[0],
            (const uint8_t*)desc->cube_faces[1],
            (const uint8_t*)desc->cube_faces[2],
            (const uint8_t*)desc->cube_faces[3],
            (const uint8_t*)desc->cube_faces[4],
            (const uint8_t*)desc->cube_faces[5],
            desc->width, desc->height, channels);
    }
    
    if (OpenGL_FormatIsFloat(desc->format))
        return OpenGL_CreateTextureHDR(r, (const float*)desc->pixels, desc->width, desc->height, channels);
    
    return OpenGL_CreateTexture2DU8(r, (const uint8_t*)desc->pixels, desc->width, desc->height, channels, desc->min_filter, desc->mag_filter);
}










// Rotates an images pixels by 90 degrees CW
uint8_t* OpenGL_RotatePixels90CW(const uint8_t* src, int w, int h, int c)
{
    if (!src)
        return NULL;

    uint8_t* dest = (uint8_t*)malloc(w * h * c);

    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            // Calculate 90-degree clockwise coordinates
            int new_x = h - 1 - y;
            int new_y = x;

            int old_index = (y * w + x) * c;
            int new_index = (new_y * h + new_x) * c;

            for (int i = 0; i < c; i++)
                dest[new_index + i] = src[old_index + i];
        }
    }

    return dest;
}










// Rotates an image's pixels by 90 degrees CCW
uint8_t* OpenGL_RotatePixels90CCW(const uint8_t* src, int w, int h, int c)
{
    if (!src)
        return NULL;

    uint8_t* dest = (uint8_t*)malloc(w * h * c);
    if (!dest)
        return NULL; // Good practice to check for allocation failure

    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            // Calculate 90-degree counter-clockwise coordinates
            int new_x = y;
            int new_y = w - 1 - x;

            int old_index = (y * w + x) * c;
            int new_index = (new_y * h + new_x) * c;

            for (int i = 0; i < c; i++)
                dest[new_index + i] = src[old_index + i];
        }
    }

    return dest;
}










// Returns an active render target from a handle, or NULL
static GLRenderTarget* OpenGL_GetRenderTarget(OpenGL_Backend* internal, RenderTargetHandle target)
{
    if (!internal || target.id == 0 || target.id >= MAX_RENDER_TARGETS)
        return NULL;

    GLRenderTarget* rt = &internal->render_target_pool[target.id];
    return rt->active ? rt : NULL;
}










// (Re)allocates a render target's attachments. The GL names stay the same so external texture references remain valid
static void OpenGL_AllocateRenderTargetStorage(OpenGL_Backend* internal, GLRenderTarget* rt, uint32_t width, uint32_t height)
{
    if (width == 0) width = 1;
    if (height == 0) height = 1;

    rt->width = width;
    rt->height = height;
    
    glBindTexture(GL_TEXTURE_2D, rt->color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    
    // Depth must match the G-buffer format so the opaque depth blit is valid
    glBindRenderbuffer(GL_RENDERBUFFER, rt->depth);
    glRenderbufferStorage(GL_RENDERBUFFER, internal->ssao.gDepthFormat, width, height);
    glBindFramebuffer(GL_FRAMEBUFFER, rt->fbo);
    
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        OpenGL_LogError(internal, "ERROR: Render target framebuffer is incomplete.");
    
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}










// Creates an offscreen color + depth target that views can render into
RenderTargetHandle OpenGL_CreateRenderTarget(Renderer* r, uint32_t width, uint32_t height)
{
    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;

    uint32_t id = 0;
    for (uint32_t i = 1; i < MAX_RENDER_TARGETS; i++)
    {
        if (!internal->render_target_pool[i].active)
        {
            id = i;
            break;
        }
    }

    if (id == 0)
    {
        OpenGL_LogError(internal, "ERROR: Render target pool is full.");
        return (RenderTargetHandle){0};
    }

    GLRenderTarget* rt = &internal->render_target_pool[id];
    memset(rt, 0, sizeof(GLRenderTarget));

    glGenFramebuffers(1, &rt->fbo);
    glGenTextures(1, &rt->color);
    glGenRenderbuffers(1, &rt->depth);

    glBindTexture(GL_TEXTURE_2D, rt->color);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // A renderbuffer must be bound once before it can be attached
    glBindRenderbuffer(GL_RENDERBUFFER, rt->depth);
    
    glBindFramebuffer(GL_FRAMEBUFFER, rt->fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rt->color, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, internal->ssao.gDepthAttachment, GL_RENDERBUFFER, rt->depth);
    glDrawBuffer(GL_COLOR_ATTACHMENT0);
    glReadBuffer(GL_COLOR_ATTACHMENT0);

    rt->active = true;
    OpenGL_AllocateRenderTargetStorage(internal, rt, width, height);
    
    return (RenderTargetHandle){id};
}










// Resizes a render target's attachments. Does nothing if the size is unchanged
void OpenGL_ResizeRenderTarget(Renderer* r, RenderTargetHandle target, uint32_t width, uint32_t height)
{
    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;
    GLRenderTarget* rt = OpenGL_GetRenderTarget(internal, target);

    if (!rt || width == 0 || height == 0 || (rt->width == width && rt->height == height))
        return;
    
    OpenGL_AllocateRenderTargetStorage(internal, rt, width, height);
}










// Removes a render target from the GPU
void OpenGL_DestroyRenderTarget(Renderer* r, RenderTargetHandle target)
{
    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;
    GLRenderTarget* rt = OpenGL_GetRenderTarget(internal, target);

    if (!rt)
        return;
    
    // Later output binds must never use a deleted framebuffer
    if (internal->state.output_fbo == rt->fbo)
        internal->state.output_fbo = 0;
    
    glDeleteFramebuffers(1, &rt->fbo);
    glDeleteTextures(1, &rt->color);
    glDeleteRenderbuffers(1, &rt->depth);
    memset(rt, 0, sizeof(GLRenderTarget));
}










// Returns the GL texture name of a render target's color attachment, or 0
uintptr_t OpenGL_GetRenderTargetTexture(Renderer* r, RenderTargetHandle target)
{
    if (!r || !r->backend_internal_data)
        return 0;

    GLRenderTarget* rt = OpenGL_GetRenderTarget((OpenGL_Backend*)r->backend_internal_data, target);
    return rt ? (uintptr_t)rt->color : 0;
}










// Returns the framebuffer of a render target. Invalid handles resolve to the default framebuffer
GLuint OpenGL_GetRenderTargetFBO(OpenGL_Backend* internal, RenderTargetHandle target)
{
    GLRenderTarget* rt = OpenGL_GetRenderTarget(internal, target);
    return rt ? rt->fbo : 0;
}