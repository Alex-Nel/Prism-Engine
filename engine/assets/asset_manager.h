#ifndef ASSET_MANAGER_H
#define ASSET_MANAGER_H



#include "core/resource_core.h"
#include "core/animation_core.h"
#include "core/mesh_core.h"
#include "core/font_core.h"
#include "render/render.h"
#include "audio/audio.h"



#define MAX_CACHED_SHADERS 8192
#define MAX_CACHED_TEXTURES 8192
#define MAX_CACHED_MESHES 8192
#define MAX_CACHED_SKINNED_MESHES 8192
#define MAX_CACHED_MODELS 8192
#define MAX_CACHED_FONTS 256
#define MAX_MATERIALS 8192



#define DEFAULT_SHADER  (ShaderHandle){0}
#define DEFAULT_TEXTURE (TextureHandle){0}



/// Single mesh/material part belonging to a `Model`.
typedef struct ModelNode
{
    bool is_skinned;
    Mesh* mesh;
    SkinnedMesh* skinned_mesh;
    Material* material;
} ModelNode;



/// Imported 3D model containing sub-meshes, optional skeleton, and animation clips.
typedef struct Model
{
    char name[MAX_NAME_LENGTH];
    
    ModelNode* nodes;    // Dynamic array of nodes (parts)
    uint32_t node_count; // How many parts this model has

    Skeleton* skeleton;

    uint32_t animation_count;
    AnimationClip** animations;
} Model;





/// Cached audio clip entry.
typedef struct AudioClip
{
    char name[MAX_NAME_LENGTH];
    uint32_t id;
    bool active;
    AudioClipHandle handle;
} AudioClip;





/// Owns CPU-side asset caches, source paths, and built-in fallback assets.
typedef struct AssetManager
{
    // --- Pointer to renderer ---

    Renderer* renderer;



    // --- Asset caches ---
    Shader shader_cache[MAX_CACHED_SHADERS];
    uint32_t shader_count;

    Texture texture_cache[MAX_CACHED_TEXTURES];
    uint32_t texture_count;

    Material material_cache[MAX_MATERIALS];
    uint32_t material_count;

    Mesh mesh_cache[MAX_CACHED_MESHES];
    uint32_t mesh_count;

    SkinnedMesh skinned_mesh_cache[MAX_CACHED_SKINNED_MESHES];
    uint32_t skinned_mesh_count;

    Model* model_cache[MAX_CACHED_MODELS];
    uint32_t model_count;

    Font font_cache[MAX_CACHED_FONTS];
    uint32_t font_count;

    RenderMaterialDesc material_gpu_desc[MAX_MATERIALS];
    bool material_gpu_desc_valid[MAX_MATERIALS];

    EnvironmentMap env_map_cache[MAX_CACHED_TEXTURES];
    uint32_t env_map_count;

    AudioClip audio_cache[MAX_AUDIO_CLIPS];
    uint32_t audio_count;


    char* material_source_paths[MAX_MATERIALS];
    char* texture_source_paths[MAX_CACHED_TEXTURES];
    char* shader_vertex_paths[MAX_CACHED_SHADERS];
    char* shader_fragment_paths[MAX_CACHED_SHADERS];
    char* audio_source_paths[MAX_AUDIO_CLIPS];
    char* model_source_paths[MAX_CACHED_MODELS];
    char* font_source_paths[MAX_CACHED_FONTS];
    char* env_map_source_paths[MAX_CACHED_TEXTURES];



    // --- Default assets ---

    Mesh* builtin_quad;
    Mesh* builtin_cube;
    Mesh* builtin_sphere;
    Texture* default_texture;
} AssetManager;










// --- Initialize and shutdown the asset manager instance ---

/// Allocates and initializes an asset manager bound to `r`, pre-creating built-in meshes and default texture.
/// @return Owned instance freed by `Asset_Shutdown`, or NULL if `r` is NULL or allocation fails.
AssetManager* Asset_Init(Renderer* r);

/// Frees all cached CPU asset data, source paths, models, and audio clips, then frees `am` (no-op if NULL).
/// @note Does not destroy GPU resources (meshes, textures, shaders, materials, environment maps).
void Asset_Shutdown(AssetManager* am);





// --- Loads assets from disk ---

/// Loads a model via `ModelLoader_Load` and caches it (does not deduplicate against already-loaded models).
/// @return Owned `Model*`, or NULL on invalid args or import failure.
/// @warning If `MAX_CACHED_MODELS` is reached, logs a warning and returns an uncached `Model*` not freed by `Asset_Shutdown`.
Model* Asset_LoadModel(AssetManager* am, const char* name, const char* filepath);

/// Loads and caches a material from a `.prismmat` JSON file (delegates to `MaterialLoader_Load`).
Material* Asset_LoadMaterial(AssetManager* am, const char* filepath);

/// Loads and caches a 2D RGBA texture (flipped vertically), deduplicating by normalized path or `name`.
/// @return Cached texture, or NULL if `am` or `name` is NULL or loading fails.
Texture* Asset_LoadTexture(AssetManager* am, const char* name, const char* filepath);

/// Loads and caches a cubemap texture from 6 faces (not flipped vertically), deduplicating by `name`.
/// @pre All 6 face images must share the same dimensions and channels.
Texture* Asset_LoadCubemapTexture(AssetManager* am, const char* name, const char* right, const char* left, const char* top, const char* bottom, const char* front, const char* back);

/// Loads and caches an HDR environment map (flipped vertically), deduplicating by normalized path (or exact `filepath` fallback).
EnvironmentMap* Asset_LoadEnvironmentMap(AssetManager* am, const char* filepath);

/// Creates and caches a skybox-only environment map (no IBL) from 6 face images, deduplicating by `name`.
EnvironmentMap* Asset_LoadEnvironmentMapFromSkybox(AssetManager* am, const char* name, const char* right, const char* left, const char* top, const char* bottom, const char* front, const char* back);

/// Bakes and caches an SDF font atlas from a TTF file, deduplicating by `name` (ignores path/size).
Font* Asset_LoadFont(AssetManager* am, const char* name, const char* filepath, float pixel_height);

/// Bakes and caches a bitmap font atlas from a TTF file, deduplicating by `name` (ignores path/size).
Font* Asset_LoadFontBitmap(AssetManager* am, const char* name, const char* filepath, float pixel_height);

/// Reads, compiles, and caches a GLSL shader program, deduplicating by normalized path pair or `name`.
/// @return Cached shader, or NULL if `am` or `name` is NULL or loading/compilation fails.
Shader* Asset_LoadShader(AssetManager* am, const char* name, const char* vert_path, const char* frag_path);

/// Loads and caches an audio clip, deduplicating by normalized path (case-insensitive) or `name`.
/// @param name Optional cache name; defaults to `filepath` if NULL or empty.
/// @return Clip handle, or `{AUDIO_INVALID_HANDLE}` on failure.
AudioClipHandle Asset_LoadAudioClip(AssetManager* am, const char* name, const char* filepath);





// --- Unload assets ---

/// Unloads a model's meshes, skeleton, and animations, removes it from the cache, and frees it.
/// @note Does not unload materials, which may be shared across models.
void Asset_UnloadModel(AssetManager* am, Model* model);

/// Destroys a non-built-in static mesh's GPU and CPU buffers and frees its cache slot.
void Asset_UnloadMesh(AssetManager* am, Mesh* mesh);

/// Destroys a skinned mesh's GPU and CPU buffers and frees its cache slot.
void Asset_UnloadSkinnedMesh(AssetManager* am, SkinnedMesh* mesh);

/// Destroys a non-built-in texture's GPU resource and frees its cache slot and source path.
void Asset_UnloadTexture(AssetManager* am, Texture* texture);

/// Destroys an environment map's GPU resource and frees its cache slot and source path.
void Asset_UnloadEnvironmentMap(AssetManager* am, EnvironmentMap* env_map);

/// Unloads a font's atlas texture and frees its cache slot and source path.
void Asset_UnloadFont(AssetManager* am, Font* font);

/// Destroys a shader's GPU resource and frees its cache slot and source paths.
void Asset_UnloadShader(AssetManager* am, Shader* shader);

/// Destroys a material's GPU resource and frees its cache slot (does not unload referenced shader or textures).
void Asset_UnloadMaterial(AssetManager* am, Material* mat);

/// Destroys an audio clip and clears its cache entry if found in `am`.
/// @note Still calls `Audio_DestroyClip(clip)` even if `am` is NULL or the handle is not cached.
void Asset_UnloadAudioClip(AssetManager* am, AudioClipHandle clip);





// --- Functions to get built in meshes and textures ---

/// Returns the lazily created built-in unit quad (`[-0.5, 0.5]` in XY, facing +Z).
Mesh* Asset_GetBuiltinQuad(AssetManager* am);

/// Returns the lazily created built-in unit cube (`[-0.5, 0.5]^3`, 24 vertices with flat normals).
Mesh* Asset_GetBuiltinCube(AssetManager* am);

/// Returns the lazily created built-in UV sphere (radius 0.5, 32x32 segments).
Mesh* Asset_GetBuiltinSphere(AssetManager* am);

/// Returns the lazily created 1x1 white fallback texture.
Texture* Asset_GetDefaultTexture(AssetManager* am);





// --- Functions to retrieve assets by name ---

/// Looks up a cached model by exact name, or NULL if not found.
Model* Asset_GetModelByName(AssetManager* am, const char* name);

/// Looks up a cached static mesh by exact name, preferring non-built-in meshes on collision.
Mesh* Asset_GetMeshByName(AssetManager* am, const char* name);

/// Looks up a cached skinned mesh by exact name, or NULL if not found.
SkinnedMesh* Asset_GetSkinnedMeshByName(AssetManager* am, const char* name);

/// Looks up a cached texture by exact name, preferring non-built-in textures on collision.
Texture* Asset_GetTextureByName(AssetManager* am, const char* name);

/// Looks up a cached material by exact name, or NULL if not found.
Material* Asset_GetMaterialByName(AssetManager* am, const char* name);

/// Looks up a cached shader by exact name, or NULL if not found.
Shader* Asset_GetShaderByName(AssetManager* am, const char* name);

/// Looks up a cached environment map by exact name, or NULL if not found.
EnvironmentMap* Asset_GetEnvironmentMapByName(AssetManager* am, const char* name);

/// Looks up a cached font by exact name, or NULL if not found.
Font* Asset_GetFontByName(AssetManager* am, const char* name);

/// Looks up a cached audio clip handle by exact name, or `{AUDIO_INVALID_HANDLE}` if not found.
AudioClipHandle Asset_GetAudioClipByName(AssetManager* am, const char* name);

/// Looks up an animation clip on `model` by exact name, or NULL if not found.
AnimationClip* Asset_GetModelAnimationByName(const Model* model, const char* name);

/// Returns the cached model owning `skeleton`, or NULL if not found.
Model* Asset_FindModelBySkeleton(AssetManager* am, const Skeleton* skeleton);

/// Returns the cached model owning `clip` and optionally writes its index to `out_clip_index`.
Model* Asset_FindModelByAnimationClip(AssetManager* am, const AnimationClip* clip, uint32_t* out_clip_index);

/// Returns the cached model owning `mesh` or `skinned` and optionally writes its node index to `out_node_index`.
Model* Asset_FindModelByMesh(AssetManager* am, const Mesh* mesh, const SkinnedMesh* skinned, uint32_t* out_node_index);





/// Allocates and activates a slot in the static mesh cache, or NULL if full or `am` is NULL.
Mesh* Asset_AllocateMesh(AssetManager* am);

/// Allocates and activates a slot in the skinned mesh cache, or NULL if full or `am` is NULL.
SkinnedMesh* Asset_AllocateSkinnedMesh(AssetManager* am);

/// Decodes and caches an RGBA texture (flipped vertically) from an in-memory image buffer.
/// @return Cached texture, or the default texture if decoding, GPU upload, or caching fails (NULL if `am` or `name` is NULL).
Texture* Asset_CreateTextureFromMemory(AssetManager* am, const char* name, const unsigned char* buffer, int length);

/// Creates and caches a 1x1 RGBA texture from a float `[0, 1]` color (clamped), deduplicating non-built-in textures by `name`.
Texture* Asset_CreateSolidColorTexture(AssetManager* am, const char* name, Color color);

/// Creates, caches, and GPU-syncs a material with default properties (white tint, metallic 0.0, roughness 0.5).
/// @param diffuse Albedo texture; NULL falls back to `Asset_GetDefaultTexture(am)`.
/// @param shader Optional shader; NULL uses the renderer default shader.
/// @return Cached material, or NULL if `am` or `name` is NULL or the pool is full.
Material* Asset_CreateMaterial(AssetManager* am, const char* name, Texture* diffuse, Shader* shader);

/// Saves a material to a `.prismmat` JSON file (delegates to `MaterialLoader_Save`).
bool Asset_SaveMaterial(AssetManager* am, Material* material, const char* filepath);

/// Creates or updates the GPU material if its descriptor differs from the last synced state.
void Asset_SyncMaterialGPU(AssetManager* am, Material* material);

/// Allocates a dynamic GPU-only mesh slot with placeholder bounds `[-99999, 99999]^3` and NULL CPU arrays.
Mesh* Asset_CreateDynamicMesh(AssetManager* am, uint32_t max_vertices, uint32_t max_indices);

/// Uploads new geometry to a dynamic mesh without copying CPU buffers or recomputing tangents/bounds.
void Asset_UpdateDynamicMesh(AssetManager* am, Mesh* mesh, Vertex3D* vertices, uint32_t vertex_count, uint32_t* indices, uint32_t index_count);

/// Copies new geometry into a static mesh (if pointers differ), recomputes tangents and bounds, and uploads to GPU.
/// No-op if any pointer is NULL or allocation fails. Does not recompute normals.
void Asset_UpdateMesh(AssetManager* am, Mesh* mesh, Vertex3D* vertices, uint32_t vertex_count, uint32_t* indices, uint32_t index_count);

/// Returns the cached name of an audio clip handle, or NULL if invalid or not found.
const char* Asset_GetAudioClipName(AssetManager* am, AudioClipHandle clip);





#endif