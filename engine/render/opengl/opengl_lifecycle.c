#include "opengl_internal.h"
#include "embedded_shaders.h"





// Initializes an OpenGL renderer.
Renderer* OpenGL_Init(const RenderInitDesc* desc)
{
    if (!desc)
        return NULL;

    void* native_window = desc->native_window;
    Render_LoadProcFn load_proc = desc->gl_load_proc;
    uint32_t init_width = desc->width;
    uint32_t init_height = desc->height;

    // Without a native window, the renderer uses the host's current context and never owns a surface
    if (!native_window && !load_proc)
    {
        Render_LogMessage(desc->log_fn, desc->log_user_data, RENDER_LOG_ERROR, "ERROR: OpenGL renderer requires a native window handle or a host GL loader.");
        return NULL;
    }

    if (native_window && !desc->gl_surface)
    {
        Render_LogMessage(desc->log_fn, desc->log_user_data, RENDER_LOG_ERROR, "ERROR: OpenGL renderer requires surface callbacks when given a native window.");
        return NULL;
    }

    Renderer* r = malloc(sizeof(Renderer));
    if (!r)
        return NULL;

    memset(r, 0, sizeof(Renderer));

    OpenGL_Backend* internal = malloc(sizeof(OpenGL_Backend));
    
    if (!internal)
    {
        free(r);
        return NULL;
    }

    memset(internal, 0, sizeof(OpenGL_Backend));
    internal->log_fn = desc->log_fn;
    internal->log_user_data = desc->log_user_data;

    if (native_window && !RenderGLSurface_Init(&internal->surface, native_window, desc->gl_surface))
    {
        OpenGL_LogError(internal, "ERROR: Failed to create OpenGL context.");
        free(internal);
        free(r);
        return NULL;
    }

    bool is_hosted = native_window == NULL;

    internal->state.window_width = init_width;
    internal->state.window_height = init_height;
    internal->state.render_width = init_width;
    internal->state.render_height = init_height;
    internal->state.viewport_x = 0;
    internal->state.viewport_y = 0;
    internal->state.viewport_width = init_width;
    internal->state.viewport_height = init_height;
    internal->state.settings.enable_ssao = true;
    internal->state.settings.enable_shadows = true;
    internal->state.settings.enable_lighting = true;
    internal->state.settings.enable_skybox = true;
    internal->state.settings.enable_transparency = true;
    internal->state.settings.wireframe_mode = false;
    internal->state.settings.shadow_map_resolution = SHADOW_MAP_RESOLUTION_DEFAULT;
    internal->state.settings.resolution_scale = 1.0f;
    internal->state.settings.gamma = 2.2f;
    internal->state.settings.exposure = 1.0f;
    internal->state.settings.max_draw_items = MAX_COMMANDS;
    internal->state.settings.max_shadow_cascades = MAX_SHADOW_CASCADES;
    internal->state.settings.max_reflection_probes = MAX_REFLECTION_PROBES;
    internal->state.settings.max_active_local_lights = 32;


    // Initialize data pools
    for (int i = 0; i < MAX_RESOURCES; i++)
    {
        internal->mesh_pool[i].active = false;
        internal->shader_pool[i].active = false;
        internal->texture_pool[i].active = false;
        internal->material_pool[i].active = false;
        internal->env_map_pool[i].active = false;
    }

    // Load OpenGL functions using the host loader or renderer-owned surface hooks
    GLADloadproc loader = is_hosted ? (GLADloadproc)load_proc : (GLADloadproc)internal->surface.ops.get_proc_address;
    if (!gladLoadGLLoader(loader))
    {
        OpenGL_LogError(internal, "ERROR: Failed to initialize OpenGL loader.");
        RenderGLSurface_Shutdown(&internal->surface);
        free(internal);
        free(r);
        return NULL;
    }

    // Set global OpenGL state
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE); // Disables drawing the inside of a mesh
    OpenGL_StatsInit(internal);

    // Create standardized std140 UBOs and bind them to fixed binding points
    glGenBuffers(OPENGL_UBO_COUNT, internal->ubos);
    for (GLuint slot = 0; slot < OPENGL_UBO_COUNT; slot++)
        glBindBufferBase(GL_UNIFORM_BUFFER, slot, internal->ubos[slot]);

    // Generate Guaranteed Default 1x1 Textures for Fallbacks & Safe Binding
    unsigned char white_pixel[4]  = { 255, 255, 255, 255 };
    unsigned char normal_pixel[4] = { 128, 128, 255, 255 };
    unsigned char black_pixel[4]  = { 0,   0,   0,   255 };

    glGenTextures(1, &internal->default_white_texture);
    glBindTexture(GL_TEXTURE_2D, internal->default_white_texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white_pixel);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    glGenTextures(1, &internal->default_normal_texture);
    glBindTexture(GL_TEXTURE_2D, internal->default_normal_texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, normal_pixel);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    glGenTextures(1, &internal->default_black_texture);
    glBindTexture(GL_TEXTURE_2D, internal->default_black_texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, black_pixel);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    // Reserve slots 1, 2, and 3 inside texture_pool exclusively for these default textures
    internal->texture_pool[1].id = internal->default_white_texture;
    internal->texture_pool[1].active = true;

    internal->texture_pool[2].id = internal->default_normal_texture;
    internal->texture_pool[2].active = true;

    internal->texture_pool[3].id = internal->default_black_texture;
    internal->texture_pool[3].active = true;


    
    // Generate Internal Skybox VAO/VBO
    float skyboxVertices[] = {
        -1.0f,  1.0f, -1.0f,  -1.0f, -1.0f, -1.0f,   1.0f, -1.0f, -1.0f,
         1.0f, -1.0f, -1.0f,   1.0f,  1.0f, -1.0f,  -1.0f,  1.0f, -1.0f,
        -1.0f, -1.0f,  1.0f,  -1.0f, -1.0f, -1.0f,  -1.0f,  1.0f, -1.0f,
        -1.0f,  1.0f, -1.0f,  -1.0f,  1.0f,  1.0f,  -1.0f, -1.0f,  1.0f,
         1.0f, -1.0f, -1.0f,   1.0f, -1.0f,  1.0f,   1.0f,  1.0f,  1.0f,
         1.0f,  1.0f,  1.0f,   1.0f,  1.0f, -1.0f,   1.0f, -1.0f, -1.0f,
        -1.0f, -1.0f,  1.0f,  -1.0f,  1.0f,  1.0f,   1.0f,  1.0f,  1.0f,
         1.0f,  1.0f,  1.0f,   1.0f, -1.0f,  1.0f,  -1.0f, -1.0f,  1.0f,
        -1.0f,  1.0f, -1.0f,   1.0f,  1.0f, -1.0f,   1.0f,  1.0f,  1.0f,
         1.0f,  1.0f,  1.0f,  -1.0f,  1.0f,  1.0f,  -1.0f,  1.0f, -1.0f,
        -1.0f, -1.0f, -1.0f,  -1.0f, -1.0f,  1.0f,   1.0f, -1.0f, -1.0f,
         1.0f, -1.0f, -1.0f,  -1.0f, -1.0f,  1.0f,   1.0f, -1.0f,  1.0f
    };

    glGenVertexArrays(1, &internal->skybox.vao);
    glGenBuffers(1, &internal->skybox.vbo);
    glBindVertexArray(internal->skybox.vao);
    glBindBuffer(GL_ARRAY_BUFFER, internal->skybox.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(skyboxVertices), &skyboxVertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    glBindVertexArray(0);



    // Generate Screen Quad
    float quadVertices[] = {
        // positions   // texCoords
        -1.0f,  1.0f,  0.0f, 1.0f,
        -1.0f, -1.0f,  0.0f, 0.0f,
        1.0f, -1.0f,  1.0f, 0.0f,

        -1.0f,  1.0f,  0.0f, 1.0f,
        1.0f, -1.0f,  1.0f, 0.0f,
        1.0f,  1.0f,  1.0f, 1.0f
    };
    glGenVertexArrays(1, &internal->quad_vao);
    glGenBuffers(1, &internal->quad_vbo);
    glBindVertexArray(internal->quad_vao);
    glBindBuffer(GL_ARRAY_BUFFER, internal->quad_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), &quadVertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    glBindVertexArray(0);



    // Generate depth map buffers for directional lights

    glGenFramebuffers(1, &internal->shadow.depthMapFBO);
    glGenTextures(1, &internal->shadow.depthMapTextureArray);

    glBindTexture(GL_TEXTURE_2D_ARRAY, internal->shadow.depthMapTextureArray);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, SHADOW_WIDTH, SHADOW_HEIGHT, MAX_SHADOW_CASCADES, 0, GL_DEPTH_COMPONENT, GL_FLOAT, NULL);

    // GL_LINEAR on a depth texture with a compare mode set gives free 2x2 hardware
    // PCF (bilinear depth comparison) per tap, which the shader's sampler2DArrayShadow uses.
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    
    // Use CLAMP_TO_BORDER so anything outside the cascade frustum is ignored
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    float borderColor[] = { 1.0f, 1.0f, 1.0f, 1.0f };
    glTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BORDER_COLOR, borderColor);

    glBindFramebuffer(GL_FRAMEBUFFER, internal->shadow.depthMapFBO);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, internal->shadow.depthMapTextureArray, 0, 0);

    // Tell OpenGL we are not writing colors to this buffer, only depth
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0); // Unbind back to default screen



    // Generate spotlight depth map buffers
    
    glGenFramebuffers(1, &internal->shadow.spotDepthMapFBO);
    glGenTextures(1, &internal->shadow.spotDepthMapTextureArray);

    glBindTexture(GL_TEXTURE_2D_ARRAY, internal->shadow.spotDepthMapTextureArray);
    // Spotlights cover a much smaller area, so a size of 1024 is enough.
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, 1024, 1024, MAX_SHADOW_CASTING_SPOTLIGHTS, 0, GL_DEPTH_COMPONENT, GL_FLOAT, NULL);

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    
    glTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BORDER_COLOR, borderColor);

    glBindFramebuffer(GL_FRAMEBUFFER, internal->shadow.spotDepthMapFBO);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, internal->shadow.spotDepthMapTextureArray, 0, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);



    // --- Generate G-Buffer ---

    uint32_t win_w = init_width;
    uint32_t win_h = init_height;

    // Depth blits require matching source/destination depth-stencil formats. Mirror the actual default framebuffer layout selected by the window system.
    // A hosted renderer only resolves into its own render targets, which use this same format.
    GLint default_depth_bits = 24;
    GLint default_stencil_bits = 8;
    if (!is_hosted)
    {
        default_stencil_bits = 0;
        glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_DEPTH, GL_FRAMEBUFFER_ATTACHMENT_DEPTH_SIZE, &default_depth_bits);
        glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_STENCIL, GL_FRAMEBUFFER_ATTACHMENT_STENCIL_SIZE, &default_stencil_bits);
    }

    if (default_stencil_bits > 0)
    {
        internal->ssao.gDepthFormat = default_depth_bits > 24 ? GL_DEPTH32F_STENCIL8 : GL_DEPTH24_STENCIL8;
        internal->ssao.gDepthAttachment = GL_DEPTH_STENCIL_ATTACHMENT;
    }
    else
    {
        internal->ssao.gDepthFormat = default_depth_bits <= 16 ? GL_DEPTH_COMPONENT16 :
                                      default_depth_bits <= 24 ? GL_DEPTH_COMPONENT24 :
                                                                 GL_DEPTH_COMPONENT32;
        internal->ssao.gDepthAttachment = GL_DEPTH_ATTACHMENT;
    }

    glGenFramebuffers(1, &internal->ssao.gBufferFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, internal->ssao.gBufferFBO);

    // Position color buffer (use RGBA16F for GPU alignment)
    glGenTextures(1, &internal->ssao.gPosition);
    glBindTexture(GL_TEXTURE_2D, internal->ssao.gPosition);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, win_w, win_h, 0, GL_RGBA, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, internal->ssao.gPosition, 0);

    // Normal color buffer
    glGenTextures(1, &internal->ssao.gNormal);
    glBindTexture(GL_TEXTURE_2D, internal->ssao.gNormal);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, win_w, win_h, 0, GL_RGBA, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, internal->ssao.gNormal, 0);

    // Albedo + Specular color buffer
    glGenTextures(1, &internal->ssao.gAlbedoSpec);
    glBindTexture(GL_TEXTURE_2D, internal->ssao.gAlbedoSpec);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, win_w, win_h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT2, GL_TEXTURE_2D, internal->ssao.gAlbedoSpec, 0);

    // Tell OpenGL we now have THREE color attachments
    uint32_t attachments[3] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2 };
    glDrawBuffers(3, attachments);

    // Create and attach depth buffer (renderbuffer)
    glGenRenderbuffers(1, &internal->ssao.gDepth);
    glBindRenderbuffer(GL_RENDERBUFFER, internal->ssao.gDepth);
    glRenderbufferStorage(GL_RENDERBUFFER, internal->ssao.gDepthFormat, win_w, win_h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, internal->ssao.gDepthAttachment, GL_RENDERBUFFER, internal->ssao.gDepth);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        OpenGL_LogError(internal, "ERROR: G-Buffer Framebuffer not complete.");

    // --- Generate linear HDR lighting target ---
    glGenFramebuffers(1, &internal->deferred.lighting_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, internal->deferred.lighting_fbo);

    glGenTextures(1, &internal->deferred.lighting_texture);
    glBindTexture(GL_TEXTURE_2D, internal->deferred.lighting_texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, win_w, win_h, 0, GL_RGBA, GL_FLOAT, NULL);
    // Linear sampling smooths the final upscale when the internal resolution is below native.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, internal->deferred.lighting_texture, 0);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        OpenGL_LogError(internal, "ERROR: Deferred lighting framebuffer not complete.");

    // --- Generate SSAO FBOs ---
    uint32_t initial_ssao_width = win_w / 2;
    uint32_t initial_ssao_height = win_h / 2;
    if (initial_ssao_width < 1) initial_ssao_width = 1;
    if (initial_ssao_height < 1) initial_ssao_height = 1;

    glGenFramebuffers(1, &internal->ssao.ssaoFBO);  
    glBindFramebuffer(GL_FRAMEBUFFER, internal->ssao.ssaoFBO);
    glGenTextures(1, &internal->ssao.ssaoColorBuffer);
    glBindTexture(GL_TEXTURE_2D, internal->ssao.ssaoColorBuffer);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RED, initial_ssao_width, initial_ssao_height, 0, GL_RED, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, internal->ssao.ssaoColorBuffer, 0);

    glGenFramebuffers(1, &internal->ssao.ssaoBlurFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, internal->ssao.ssaoBlurFBO);
    glGenTextures(1, &internal->ssao.ssaoColorBufferBlur);
    glBindTexture(GL_TEXTURE_2D, internal->ssao.ssaoColorBufferBlur);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RED, initial_ssao_width, initial_ssao_height, 0, GL_RED, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, internal->ssao.ssaoColorBufferBlur, 0);



    // Pre-fill SSAO buffers with white (1.0 = no occlusion) so the lit pass is safe before the first compute.
    glBindFramebuffer(GL_FRAMEBUFFER, internal->ssao.ssaoFBO);
    glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    glBindFramebuffer(GL_FRAMEBUFFER, internal->ssao.ssaoBlurFBO);
    glClear(GL_COLOR_BUFFER_BIT);

    // 1x1 white texture used when SSAO is disabled in the forward pass.
    float ssao_fallback = 1.0f;
    glGenTextures(1, &internal->ssao.fallbackWhiteTexture);
    glBindTexture(GL_TEXTURE_2D, internal->ssao.fallbackWhiteTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, 1, 1, 0, GL_RED, GL_FLOAT, &ssao_fallback);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);



    // --- Generate SSAO Kernel & Noise Texture ---
    for (int i = 0; i < 64; ++i)
    {
        Vector3 sample = {
            ((float)rand() / (float)RAND_MAX) * 2.0f - 1.0f,
            ((float)rand() / (float)RAND_MAX) * 2.0f - 1.0f,
            ((float)rand() / (float)RAND_MAX) // Z is 0 to 1 to form a hemisphere
        };
        sample = Vector3Normalize(sample);
        
        // Push samples closer to the origin for better occlusion results
        float scale = (float)i / 64.0f;
        scale = 0.1f + (scale * scale) * (1.0f - 0.1f); // Lerp
        
        sample.x *= scale;
        sample.y *= scale;
        sample.z *= scale;
        internal->ssao.kernel[i] = sample;
    }

    float ssaoNoise[16 * 4];
    for (int i = 0; i < 16; i++)
    {
        ssaoNoise[i * 4 + 0] = ((float)rand() / (float)RAND_MAX) * 2.0f - 1.0f;
        ssaoNoise[i * 4 + 1] = ((float)rand() / (float)RAND_MAX) * 2.0f - 1.0f;
        ssaoNoise[i * 4 + 2] = 0.0f;
        ssaoNoise[i * 4 + 3] = 0.0f;
    }
    
    glGenTextures(1, &internal->ssao.noiseTexture);
    glBindTexture(GL_TEXTURE_2D, internal->ssao.noiseTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, 4, 4, 0, GL_RGBA, GL_FLOAT, ssaoNoise);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); // MUST repeat to tile over screen
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

    OpenGL_BindOutputFramebuffer(internal);


    // Generate light spheres
    OpenGL_GenerateLightSphere(internal);


    // Generate Point Light Cubemap Array    
    glGenFramebuffers(1, &internal->shadow.pointDepthMapFBO);
    
    for (int i = 0; i < MAX_SHADOW_CASTING_POINT_LIGHTS; i++)
    {
        glGenTextures(1, &internal->shadow.pointDepthMaps[i]);
        glBindTexture(GL_TEXTURE_CUBE_MAP, internal->shadow.pointDepthMaps[i]);
        
        // Allocate the 6 faces individually
        for (unsigned int face = 0; face < 6; ++face)
        {
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, GL_DEPTH_COMPONENT24, 
                         1024, 1024, 0, GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
        }
        
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, internal->shadow.pointDepthMapFBO);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);



    // Initialize all pipelines
    OpenGL_InitPipelines(internal);


    // Generate buffers for IBL pipeline after initialization
    glGenFramebuffers(1, &internal->ibl.capture_fbo);
    glGenRenderbuffers(1, &internal->ibl.capture_rbo);

    glBindFramebuffer(GL_FRAMEBUFFER, internal->ibl.capture_fbo);
    glBindRenderbuffer(GL_RENDERBUFFER, internal->ibl.capture_rbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, 512, 512);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, internal->ibl.capture_rbo);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);




    r->backend_internal_data = internal;
    OpenGL_OverlayInit(r);

    r->api = GRAPHICS_API_OPENGL;
    r->Shutdown = OpenGL_Shutdown;
    r->SetVSync = OpenGL_SetVSync;
    r->MakeCurrent = OpenGL_MakeCurrent;
    r->ReleaseCurrent = OpenGL_ReleaseCurrent;

    r->CreateMesh = OpenGL_CreateMesh;
    r->UpdateMesh = OpenGL_UpdateMesh;
    r->DestroyMesh = OpenGL_DestroyMesh;

    r->CreateTexture = OpenGL_CreateTexture;
    r->DestroyTexture = OpenGL_DestroyTexture;

    r->CreateShader = OpenGL_CreateShader;
    r->DestroyShader = OpenGL_DestroyShader;

    r->CreateMaterial = OpenGL_CreateMaterial;
    r->UpdateMaterial = OpenGL_UpdateMaterial;
    r->DestroyMaterial = OpenGL_DestroyMaterial;

    r->CreateEnvironmentMap = OpenGL_CreateEnvironmentMap;
    r->DestroyEnvironmentMap = OpenGL_DestroyEnvironmentMap;

    r->CreateRenderTarget = OpenGL_CreateRenderTarget;
    r->ResizeRenderTarget = OpenGL_ResizeRenderTarget;
    r->DestroyRenderTarget = OpenGL_DestroyRenderTarget;
    r->GetRenderTargetTexture = OpenGL_GetRenderTargetTexture;

    r->DrawWorld = OpenGL_DrawWorld;
    r->DrawFrame = OpenGL_DrawFrame;

    r->SetSettings = OpenGL_SetSettings;
    r->GetSettings = OpenGL_GetSettings;

    return r;
}










// Shuts down an OpenGL renderer
void OpenGL_Shutdown(Renderer* r)
{
    if (!r || !r->backend_internal_data)
        return;

    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;

    OpenGL_OverlayShutdown(r);
    OpenGL_StatsShutdown(internal);

    // Clear out any pending draw commands
    internal->command_count = 0;

    // Environment maps contain IBL textures. Free them before the texture pool
    for (uint32_t i = 1; i < MAX_RESOURCES; i++)
    {
        if (internal->env_map_pool[i].active)
            Render_DestroyEnvironmentMap(r, (EnvironmentMapHandle){i});
    }

    // Destroy all render targets
    for (uint32_t i = 1; i < MAX_RENDER_TARGETS; i++)
    {
        if (internal->render_target_pool[i].active)
            OpenGL_DestroyRenderTarget(r, (RenderTargetHandle){i});
    }

    // Garbage Collector Loop. We start at 1 because index 0 is the "Invalid/Null" handle.
    for (uint32_t i = 1; i < MAX_RESOURCES; i++)
    {
        if (internal->mesh_pool[i].active)
            Render_DestroyMesh(r, (MeshHandle){i});
        
        if (internal->texture_pool[i].active)
            Render_DestroyTexture(r, (TextureHandle){i});
        
        if (internal->shader_pool[i].active)
            Render_DestroyShader(r, (ShaderHandle){i});

        if (internal->material_pool[i].active)
            Render_DestroyMaterial(r, (MaterialHandle){i});
    }

    // Clean up internal pipeline GL objects
    glDeleteVertexArrays(1, &internal->quad_vao);
    glDeleteBuffers(1, &internal->quad_vbo);
    glDeleteVertexArrays(1, &internal->skybox.vao);
    glDeleteBuffers(1, &internal->skybox.vbo);

    glDeleteFramebuffers(1, &internal->deferred.lighting_fbo);
    glDeleteTextures(1, &internal->deferred.lighting_texture);
    glDeleteVertexArrays(1, &internal->deferred.sphere_vao);
    glDeleteBuffers(1, &internal->deferred.sphere_vbo);
    glDeleteBuffers(1, &internal->deferred.sphere_ebo);

    glDeleteFramebuffers(1, &internal->shadow.depthMapFBO);
    glDeleteTextures(1, &internal->shadow.depthMapTextureArray);
    glDeleteFramebuffers(1, &internal->shadow.spotDepthMapFBO);
    glDeleteTextures(1, &internal->shadow.spotDepthMapTextureArray);
    glDeleteFramebuffers(1, &internal->shadow.pointDepthMapFBO);
    glDeleteTextures(MAX_SHADOW_CASTING_POINT_LIGHTS, internal->shadow.pointDepthMaps);

    glDeleteFramebuffers(1, &internal->ssao.gBufferFBO);
    glDeleteTextures(1, &internal->ssao.gPosition);
    glDeleteTextures(1, &internal->ssao.gNormal);
    glDeleteTextures(1, &internal->ssao.gAlbedoSpec);
    glDeleteRenderbuffers(1, &internal->ssao.gDepth);
    glDeleteFramebuffers(1, &internal->ssao.ssaoFBO);
    glDeleteFramebuffers(1, &internal->ssao.ssaoBlurFBO);
    glDeleteTextures(1, &internal->ssao.ssaoColorBuffer);
    glDeleteTextures(1, &internal->ssao.ssaoColorBufferBlur);
    glDeleteTextures(1, &internal->ssao.noiseTexture);
    glDeleteTextures(1, &internal->ssao.fallbackWhiteTexture);

    glDeleteFramebuffers(1, &internal->ibl.capture_fbo);
    glDeleteRenderbuffers(1, &internal->ibl.capture_rbo);

    glDeleteBuffers(OPENGL_UBO_COUNT, internal->ubos);
    RenderGLSurface_Shutdown(&internal->surface);
    free(internal);
    free(r);
}










// Presents the OpenGL context to the surface. A hosted renderer instead hands the default framebuffer back to the host.
void OpenGL_Present(Renderer* r)
{
    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;

    if (!internal->surface.native_window)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return;
    }

    RenderGLSurface_Present(&internal->surface);
}










// Enabled/Disabled VSynx for the rendering surface
void OpenGL_SetVSync(Renderer* r, bool enabled)
{
    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;

    // A host owns the swap interval of its own context.
    if (!internal->surface.native_window)
        return;

    RenderGLSurface_SetVSync(&internal->surface, enabled);
}










// Makes the OpenGL surface current on the window
bool OpenGL_MakeCurrent(Renderer* r)
{
    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;
    return RenderGLSurface_MakeCurrent(&internal->surface);
}










// Releases the current OpenGL context from the window
void OpenGL_ReleaseCurrent(Renderer* r)
{
    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;
    RenderGLSurface_ReleaseCurrent(&internal->surface);
}










// Generates a simple low-poly UV sphere for light volumes
void OpenGL_GenerateLightSphere(OpenGL_Backend* internal)
{
    const int rings = 32;
    const int sectors = 32;
    const float PI = 3.14159265359f;

    float vertices[32 * 32 * 3];
    uint32_t indices[32 * 32 * 6];
    
    int v = 0;
    for (int r = 0; r < rings; r++)
    {
        for (int s = 0; s < sectors; s++)
        {
            float const y = sin(-PI/2.0f + PI * r / (float)(rings-1));
            float const x = cos(2*PI * s / (float)(sectors-1)) * sin(PI * r / (float)(rings-1));
            float const z = sin(2*PI * s / (float)(sectors-1)) * sin(PI * r / (float)(rings-1));

            vertices[v++] = x; vertices[v++] = y; vertices[v++] = z;
        }
    }

    int i = 0;

    for (int r = 0; r < rings - 1; r++)
    {
        for (int s = 0; s < sectors - 1; s++)
        {
            indices[i++] = r * sectors + s;
            indices[i++] = r * sectors + (s+1);
            indices[i++] = (r+1) * sectors + (s+1);
            indices[i++] = r * sectors + s;
            indices[i++] = (r+1) * sectors + (s+1);
            indices[i++] = (r+1) * sectors + s;
        }
    }

    internal->deferred.sphere_index_count = i;

    glGenVertexArrays(1, &internal->deferred.sphere_vao);
    glGenBuffers(1, &internal->deferred.sphere_vbo);
    glGenBuffers(1, &internal->deferred.sphere_ebo);

    glBindVertexArray(internal->deferred.sphere_vao);
    glBindBuffer(GL_ARRAY_BUFFER, internal->deferred.sphere_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, internal->deferred.sphere_ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    glBindVertexArray(0);
}










// Initializes all OpenGL pipelines with their default shaders
void OpenGL_InitPipelines(OpenGL_Backend* internal)
{
    // 1. Forward Pipeline (Main Lit Shaders)
    internal->forward.default_shader = OpenGL_CompileInternalShader(internal, "Forward Default", EMBEDDED_SHADER_FORWARD_DEFAULT_VERT, NULL, EMBEDDED_SHADER_FORWARD_DEFAULT_FRAG);
    internal->forward.animated_shader = OpenGL_CompileInternalShader(internal, "Forward Animated", EMBEDDED_SHADER_FORWARD_ANIMATED_VERT, NULL, EMBEDDED_SHADER_FORWARD_DEFAULT_FRAG);
    
    // 2. Deferred Pipeline
    internal->deferred.deferred_shader = OpenGL_CompileInternalShader(internal, "Deferred Main", EMBEDDED_SHADER_DEFERRED_DEFERRED_LIGHT_VERT, NULL, EMBEDDED_SHADER_DEFERRED_DEFERRED_LIGHT_FRAG);
    internal->deferred.volume_shader = OpenGL_CompileInternalShader(internal, "Deferred Volume", EMBEDDED_SHADER_DEFERRED_DEFERRED_VOLUME_VERT, NULL, EMBEDDED_SHADER_DEFERRED_DEFERRED_VOLUME_FRAG);
    internal->deferred.spot_volume_shader = OpenGL_CompileInternalShader(internal, "Deferred Spot Volume", EMBEDDED_SHADER_DEFERRED_DEFERRED_VOLUME_VERT, NULL, EMBEDDED_SHADER_DEFERRED_DEFERRED_SPOT_VOLUME_FRAG);
    internal->deferred.probe_volume_shader = OpenGL_CompileInternalShader(internal, "Deferred Probe Volume", EMBEDDED_SHADER_DEFERRED_DEFERRED_LIGHT_VERT, NULL, EMBEDDED_SHADER_DEFERRED_DEFERRED_PROBE_VOLUME_FRAG);
    internal->deferred.post_shader = OpenGL_CompileInternalShader(internal, "Deferred Post", EMBEDDED_SHADER_DEFERRED_DEFERRED_LIGHT_VERT, NULL, EMBEDDED_SHADER_DEFERRED_DEFERRED_POST_FRAG);

    // 3. Shadow Pipeline
    internal->shadow.static_shader = OpenGL_CompileInternalShader(internal, "Shadow Static", EMBEDDED_SHADER_SHADOW_SHADOW_VERT, NULL, EMBEDDED_SHADER_SHADOW_SHADOW_FRAG);
    internal->shadow.skinned_shader = OpenGL_CompileInternalShader(internal, "Shadow Skinned", EMBEDDED_SHADER_SHADOW_SHADOW_SKINNED_VERT, NULL, EMBEDDED_SHADER_SHADOW_SHADOW_FRAG);
    internal->shadow.point_static_shader = OpenGL_CompileInternalShader(internal, "Shadow Point Static", EMBEDDED_SHADER_SHADOW_SHADOW_POINT_STATIC_VERT, NULL, EMBEDDED_SHADER_SHADOW_SHADOW_POINT_FRAG);
    internal->shadow.point_skinned_shader = OpenGL_CompileInternalShader(internal, "Shadow Point Skinned", EMBEDDED_SHADER_SHADOW_SHADOW_POINT_SKINNED_VERT, NULL, EMBEDDED_SHADER_SHADOW_SHADOW_POINT_FRAG);

    // 4. Skybox Pipeline
    internal->skybox.default_shader = OpenGL_CompileInternalShader(internal, "Skybox", EMBEDDED_SHADER_SKYBOX_SKYBOX_VERT, NULL, EMBEDDED_SHADER_SKYBOX_SKYBOX_FRAG);

    // 5. Generic overlay pipeline used by retained and immediate UI
    internal->overlay.shader = OpenGL_CompileInternalShader(internal, "Overlay Shader", EMBEDDED_SHADER_UI_UI_VERT, NULL, EMBEDDED_SHADER_UI_UI_FRAG);

    // 6. SSAO Pipeline
    internal->ssao.g_buffer_shader = OpenGL_CompileInternalShader(internal, "G-Buffer", EMBEDDED_SHADER_SSAO_G_BUFFER_VERT, NULL, EMBEDDED_SHADER_SSAO_G_BUFFER_FRAG);
    internal->ssao.g_buffer_skinned_shader = OpenGL_CompileInternalShader(internal, "G-Buffer Skinned", EMBEDDED_SHADER_SSAO_G_BUFFER_SKINNED_VERT, NULL, EMBEDDED_SHADER_SSAO_G_BUFFER_FRAG);
    internal->ssao.ssao_shader = OpenGL_CompileInternalShader(internal, "SSAO Compute", EMBEDDED_SHADER_SSAO_SSAO_VERT, NULL, EMBEDDED_SHADER_SSAO_SSAO_FRAG);
    internal->ssao.blur_shader = OpenGL_CompileInternalShader(internal, "SSAO Blur", EMBEDDED_SHADER_SSAO_SSAO_VERT, NULL, EMBEDDED_SHADER_SSAO_SSAO_BLUR_FRAG);

    // 7. IBL Precomputation Pipeline
    internal->ibl.equirectangular_to_cubemap = OpenGL_CompileInternalShader(internal, "Equirectangular to Cubemap", EMBEDDED_SHADER_IBL_CUBEMAP_VERT, NULL, EMBEDDED_SHADER_IBL_EQUIRECTANGULAR_TO_CUBEMAP_FRAG);
    internal->ibl.irradiance_convolution = OpenGL_CompileInternalShader(internal, "Irradiance Convolution", EMBEDDED_SHADER_IBL_CUBEMAP_VERT, NULL, EMBEDDED_SHADER_IBL_IRRADIANCE_CONVOLUTION_FRAG);
    internal->ibl.prefilter = OpenGL_CompileInternalShader(internal, "Prefilter", EMBEDDED_SHADER_IBL_CUBEMAP_VERT, NULL, EMBEDDED_SHADER_IBL_PREFILTER_FRAG);
    internal->ibl.brdf = OpenGL_CompileInternalShader(internal, "BRDF LUT", EMBEDDED_SHADER_IBL_BRDF_VERT, NULL, EMBEDDED_SHADER_IBL_BRDF_FRAG);
    internal->ibl.probe_skybox = OpenGL_CompileInternalShader(internal, "Probe Skybox", EMBEDDED_SHADER_SKYBOX_SKYBOX_VERT, NULL, EMBEDDED_SHADER_IBL_PROBE_SKYBOX_FRAG);
}










// Returns one scaled render-target dimension while guaranteeing a usable texture size.
static uint32_t OpenGL_ScaledRenderDimension(uint32_t window_dimension, float scale)
{
    uint32_t scaled = (uint32_t)((float)window_dimension * scale + 0.5f);

    if (scaled > 0)
        return scaled;
    else
        return 1;
}










// Reallocates all window-sized deferred targets. UI and the default framebuffer remain native resolution.
static void OpenGL_ResizeRenderTargets(OpenGL_Backend* internal, uint32_t render_width, uint32_t render_height)
{
    if (!internal || render_width == 0 || render_height == 0)
        return;

    internal->state.render_width = render_width;
    internal->state.render_height = render_height;

    glBindTexture(GL_TEXTURE_2D, internal->ssao.gPosition);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, render_width, render_height, 0, GL_RGBA, GL_FLOAT, NULL);

    glBindTexture(GL_TEXTURE_2D, internal->ssao.gNormal);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, render_width, render_height, 0, GL_RGBA, GL_FLOAT, NULL);

    glBindTexture(GL_TEXTURE_2D, internal->ssao.gAlbedoSpec);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, render_width, render_height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);

    glBindRenderbuffer(GL_RENDERBUFFER, internal->ssao.gDepth);
    glRenderbufferStorage(GL_RENDERBUFFER, internal->ssao.gDepthFormat, render_width, render_height);

    glBindFramebuffer(GL_FRAMEBUFFER, internal->ssao.gBufferFBO);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        OpenGL_LogError(internal, "ERROR: Resized G-Buffer framebuffer is incomplete.");

    glBindTexture(GL_TEXTURE_2D, internal->deferred.lighting_texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, render_width, render_height, 0, GL_RGBA, GL_FLOAT, NULL);

    glBindFramebuffer(GL_FRAMEBUFFER, internal->deferred.lighting_fbo);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        OpenGL_LogError(internal, "ERROR: Resized deferred lighting framebuffer is incomplete.");

    uint32_t ssao_width = render_width / 2;
    uint32_t ssao_height = render_height / 2;
    if (ssao_width < 1) ssao_width = 1;
    if (ssao_height < 1) ssao_height = 1;

    glBindTexture(GL_TEXTURE_2D, internal->ssao.ssaoColorBuffer);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RED, ssao_width, ssao_height, 0, GL_RED, GL_FLOAT, NULL);

    glBindTexture(GL_TEXTURE_2D, internal->ssao.ssaoColorBufferBlur);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RED, ssao_width, ssao_height, 0, GL_RED, GL_FLOAT, NULL);

    glBindFramebuffer(GL_FRAMEBUFFER, internal->ssao.ssaoFBO);
    glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    
    glBindFramebuffer(GL_FRAMEBUFFER, internal->ssao.ssaoBlurFBO);
    glClear(GL_COLOR_BUFFER_BIT);
    
    OpenGL_BindOutputFramebuffer(internal);
}










// Resizes G-buffer / SSAO / lighting targets and the default framebuffer viewport
void OpenGL_Resize(Renderer* r, uint32_t width, uint32_t height)
{
    if (!r || !r->backend_internal_data || width == 0 || height == 0)
        return;

    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;

    internal->state.window_width = width;
    internal->state.window_height = height;

    float scale = internal->state.settings.resolution_scale;
    if (scale <= 0.0f)
        scale = 1.0f;

    uint32_t render_width = OpenGL_ScaledRenderDimension(width, scale);
    uint32_t render_height = OpenGL_ScaledRenderDimension(height, scale);
    if (internal->state.render_width != render_width || internal->state.render_height != render_height)
        OpenGL_ResizeRenderTargets(internal, render_width, render_height);

    glViewport(0, 0, width, height);
}










// Sets OpenGL settings from a given settings struct
void OpenGL_SetSettings(Renderer* r, const RendererSettings* settings)
{
    if (!r || !r->backend_internal_data || !settings)
        return;
    
    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;

    uint32_t new_res = settings->shadow_map_resolution;
    if (new_res == 0)
        new_res = internal->state.settings.shadow_map_resolution;

    // Check if shadow map resolution changed and reallocate if necessary
    if (new_res != internal->state.settings.shadow_map_resolution && new_res > 0)
    {
        if (internal->shadow.depthMapTextureArray != 0)
        {
            glBindTexture(GL_TEXTURE_2D_ARRAY, internal->shadow.depthMapTextureArray);
            glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, new_res, new_res, MAX_SHADOW_CASCADES, 0, GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
            glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        }

        internal->state.settings.shadow_map_resolution = new_res;
    }


    internal->state.settings.enable_ssao = settings->enable_ssao;
    internal->state.settings.enable_shadows = settings->enable_shadows;
    internal->state.settings.enable_lighting = settings->enable_lighting;
    internal->state.settings.enable_skybox = settings->enable_skybox;
    internal->state.settings.enable_transparency = settings->enable_transparency;
    internal->state.settings.wireframe_mode = settings->wireframe_mode;

    if (settings->resolution_scale > 0.0f)
    {
        float new_scale = settings->resolution_scale;
        if (new_scale < 0.25f) new_scale = 0.25f;
        if (new_scale > 1.0f) new_scale = 1.0f;

        internal->state.settings.resolution_scale = new_scale;
        
        uint32_t render_width = OpenGL_ScaledRenderDimension(internal->state.window_width, new_scale);
        uint32_t render_height = OpenGL_ScaledRenderDimension(internal->state.window_height, new_scale);
        
        if (internal->state.render_width != render_width || internal->state.render_height != render_height)
            OpenGL_ResizeRenderTargets(internal, render_width, render_height);
    }

    if (settings->gamma > 0.01f)
        internal->state.settings.gamma = settings->gamma;

    if (settings->exposure > 0.001f)
        internal->state.settings.exposure = settings->exposure;

    uint32_t max_items = settings->max_draw_items;
    if (max_items == 0 || max_items > MAX_COMMANDS)
        max_items = MAX_COMMANDS;
    
    internal->state.settings.max_draw_items = max_items;
    internal->state.settings.max_shadow_cascades = MAX_SHADOW_CASCADES;
    internal->state.settings.max_reflection_probes = MAX_REFLECTION_PROBES;
    internal->state.settings.max_active_local_lights = settings->max_active_local_lights;
}










// Returns all the openGL settings in a struct
RendererSettings OpenGL_GetSettings(Renderer* r)
{
    if (!r || !r->backend_internal_data)
    {
        RendererSettings empty = {0};
        return empty;
    }

    OpenGL_Backend* internal = (OpenGL_Backend*)r->backend_internal_data;
    
    return internal->state.settings;
}