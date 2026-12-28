#ifndef OPENGL_UNIFORMS_H
#define OPENGL_UNIFORMS_H



#include "core/math_core.h"
#include "core/mesh_core.h"
#include <stdint.h>





// Standardized std140 UBO binding indices shared with future Vulkan descriptor sets
typedef enum OpenGL_UBOSlot
{
    OPENGL_UBO_FRAME    = 0,
    OPENGL_UBO_DRAW     = 1,
    OPENGL_UBO_MATERIAL = 2,
    OPENGL_UBO_LIGHTING = 3,
    OPENGL_UBO_SKIN     = 4,
    OPENGL_UBO_PASS     = 5,
    OPENGL_UBO_COUNT
} OpenGL_UBOSlot;





// Standardized fragment texture binding indices (OpenGL 3.3 guarantees 0..15)
typedef enum OpenGL_TexSlot
{
    OPENGL_TEX_SLOT_ALBEDO           = 0, // Also UI font, equirect, HDR post, SSAO blur, skybox
    OPENGL_TEX_SLOT_NORMAL           = 1, // Also G-buffer gPosition
    OPENGL_TEX_SLOT_METALLIC         = 2, // Also G-buffer gNormal
    OPENGL_TEX_SLOT_ROUGHNESS        = 3, // Also G-buffer gAlbedoSpec
    OPENGL_TEX_SLOT_AO               = 4, // Also SSAO noise
    OPENGL_TEX_SLOT_EMISSIVE         = 5, // Also SSAO map
    OPENGL_TEX_SLOT_SHADOW_DIR       = 6, // Directional CSM texture2DArrayShadow
    OPENGL_TEX_SLOT_SHADOW_SPOT      = 7, // Spot light texture2DArrayShadow
    OPENGL_TEX_SLOT_SHADOW_POINT     = 8, // Point light samplerCubeShadow
    OPENGL_TEX_SLOT_IBL_IRRADIANCE   = 9,
    OPENGL_TEX_SLOT_IBL_PREFILTER    = 10,
    OPENGL_TEX_SLOT_IBL_BRDF_LUT     = 11,
    OPENGL_TEX_SLOT_PROBE_IRRADIANCE = 12,
    OPENGL_TEX_SLOT_PROBE_PREFILTER  = 13
} OpenGL_TexSlot;





// --- Shared UBO blocks ---

// Slot 0: per-view / per-frame data
typedef struct GLSL_FrameBlock
{
    Matrix4 view;
    Matrix4 projection;
    float   view_pos_gamma[4]; // xyz = viewPos, w = gamma
    float   screen_tone[4];    // xy = screenSize, z = exposure, w = enableSSAO (0.0 or 1.0)
    float   ambient[4];        // xyz = globalAmbientColor, w = globalAmbientIllumination
    int32_t debug_params[4];   // x = iblDebugMode
} GLSL_FrameBlock;
_Static_assert(sizeof(GLSL_FrameBlock) == 192, "GLSL_FrameBlock std140 size mismatch");



// Slot 1: per-draw transform & flags
typedef struct GLSL_DrawBlock
{
    Matrix4 model;
    Matrix4 light_space_matrix;
    float   flags[4]; // x = receiveShadows, y = unlit, z = sdfAlpha, w = captureLinearRadiance
} GLSL_DrawBlock;
_Static_assert(sizeof(GLSL_DrawBlock) == 144, "GLSL_DrawBlock std140 size mismatch");



// Slot 2: per-material parameters
typedef struct GLSL_MaterialBlock
{
    float   albedo_tint[4]; // rgb = tint, a = tintAlpha
    float   factors[4];     // x = metallicFactor, y = roughnessFactor
    int32_t tex_flags[4];   // x = hasNormal, y = hasMetallic, z = hasRoughness, w = hasAO
} GLSL_MaterialBlock;
_Static_assert(sizeof(GLSL_MaterialBlock) == 48, "GLSL_MaterialBlock std140 size mismatch");



// Slot 4: per-skinned-draw bone palette (kept separate from DrawBlock so static draws skip 8 KiB)
typedef struct GLSL_SkinBlock
{
    Matrix4 bone_matrices[MAX_BONES];
} GLSL_SkinBlock;
_Static_assert(sizeof(GLSL_SkinBlock) == sizeof(Matrix4) * MAX_BONES, "GLSL_SkinBlock std140 size mismatch");





// --- PassBlock structs (all bound to OPENGL_UBO_PASS, slot 5) ---

// UI overlay pass (ui.vert / ui.frag)
typedef struct GLSL_OverlayPassBlock
{
    Matrix4 proj;
    int32_t params[4]; // x = sdf (0 or 1)
} GLSL_OverlayPassBlock;
_Static_assert(sizeof(GLSL_OverlayPassBlock) == 80, "GLSL_OverlayPassBlock std140 size mismatch");



// Skybox and probe skybox pass (skybox.vert / skybox.frag / probe_skybox.frag)
typedef struct GLSL_SkyboxPassBlock
{
    Matrix4 view;
    Matrix4 projection;
    float   params[4]; // x = gamma, y = exposure, z = isHDR (0.0 or 1.0)
} GLSL_SkyboxPassBlock;
_Static_assert(sizeof(GLSL_SkyboxPassBlock) == 144, "GLSL_SkyboxPassBlock std140 size mismatch");



// IBL cubemap capture pass (cubemap.vert / equirect / irradiance / prefilter)
typedef struct GLSL_IBLPassBlock
{
    Matrix4 projection;
    Matrix4 view;
    float   params[4]; // x = roughness
} GLSL_IBLPassBlock;
_Static_assert(sizeof(GLSL_IBLPassBlock) == 144, "GLSL_IBLPassBlock std140 size mismatch");



// Point-light shadow pass (shadow_point.frag)
typedef struct GLSL_PointShadowPassBlock
{
    float light_pos_far[4]; // xyz = lightPos, w = farPlane
} GLSL_PointShadowPassBlock;
_Static_assert(sizeof(GLSL_PointShadowPassBlock) == 16, "GLSL_PointShadowPassBlock std140 size mismatch");



// SSAO compute pass (ssao.frag)
typedef struct GLSL_SSAOPassBlock
{
    float   samples[16][4]; // xyz = sample direction
    float   params[4];      // x = radius, y = bias, zw = noiseScale
    int32_t counts[4];      // x = kernelSize
} GLSL_SSAOPassBlock;
_Static_assert(sizeof(GLSL_SSAOPassBlock) == 288, "GLSL_SSAOPassBlock std140 size mismatch");





#endif // OPENGL_UNIFORMS_H