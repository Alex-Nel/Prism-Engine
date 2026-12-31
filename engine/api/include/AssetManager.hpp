#pragma once

#include <string>
#include <cstdint>
#include "Audio.hpp"
#include "core/Font.hpp"
#include "core/Material.hpp"
#include "core/Mesh.hpp"
#include "PrismAPI.hpp"



namespace Prism
{

    // ==========================================
    // Model Wrapper
    // ==========================================

    /// Non-owning handle wrapping a loaded model asset.
    class PRISM_API Model 
    {
    private:
        void* m_Handle;

    public:
        Model(void* raw_model = nullptr) : m_Handle(raw_model) {}

        /// Returns the underlying C `Model*` pointer.
        void* GetRawModel() const { return m_Handle; }

        /// Returns whether this handle references a non-null model.
        bool IsValid() const { return m_Handle != nullptr; }

        /// Returns the model's raw `Skeleton*` pointer, or null if invalid.
        void* GetRawSkeleton() const;

        /// Returns the number of animation clips in the model (0 if invalid).
        uint32_t GetAnimationCount() const;

        /// Returns the animation clip at `index`, or an invalid clip if invalid or out of range.
        Prism::AnimationClip GetAnimation(uint32_t index) const;

        /// Looks up an animation clip by exact name, returning an invalid clip if invalid or not found.
        Prism::AnimationClip GetAnimation(const std::string& name) const;

        /// Returns the material assigned to node `mesh_index`, or an invalid material if invalid or out of range.
        Prism::Material GetMaterial(uint32_t mesh_index) const;

        /// Returns the number of mesh nodes in the model (0 if invalid).
        uint32_t GetMeshCount() const;

        /// Returns whether node `index` holds a skinned mesh (false if invalid or out of range).
        bool IsMeshSkinned(uint32_t index) const;

        /// Returns the static mesh at node `index`, or an invalid handle if invalid or out of range.
        Prism::Mesh GetMesh(uint32_t index) const;

        /// Returns the skinned mesh at node `index`, or an invalid handle if invalid or out of range.
        Prism::SkinnedMesh GetSkinnedMesh(uint32_t index) const;
    };





    // ==========================================
    // Asset Manager Static Class
    // ==========================================
    
    /// Static facade over the active engine's `AssetManager` for loading, querying, and unloading assets.
    class PRISM_API AssetManager
    {
    public:
        AssetManager() = delete;


        // --- Loading Methods ---
        
        /// Loads a model file under `name` (or returns the cached handle if already loaded).
        static Model LoadModel(const std::string& name, const std::string& filepath);
        /// Loads a material asset from `filepath`.
        static Material LoadMaterial(const std::string& filepath);
        /// Compiles and caches a vertex/fragment shader pair under `name`.
        static Shader LoadShader(const std::string& name, const std::string& vertPath, const std::string& fragPath);
        /// Loads and caches an audio clip under `name`.
        static AudioClip LoadAudioClip(const std::string& name, const std::string& filepath);

        /// Looks up a previously loaded model by name (invalid handle if not found).
        static Model GetModelByName(const std::string& name);
        /// Looks up a previously loaded static mesh by name (invalid handle if not found).
        static Mesh GetMeshByName(const std::string& name);
        /// Looks up a previously loaded skinned mesh by name (invalid handle if not found).
        static SkinnedMesh GetSkinnedMeshByName(const std::string& name);
        /// Looks up a previously loaded texture by name (invalid handle if not found).
        static Texture GetTextureByName(std::string name);
        /// Looks up a previously loaded material by name (invalid handle if not found).
        static Material GetMaterialByName(std::string name);
        /// Looks up a previously loaded shader by name (invalid handle if not found).
        static Shader GetShaderByName(const std::string& name);
        /// Looks up a previously loaded environment map by name (invalid handle if not found).
        static EnvironmentMap GetEnvironmentMapByName(const std::string& name);
        /// Looks up a previously loaded font by name (invalid handle if not found).
        static Font GetFontByName(const std::string& name);
        /// Looks up a previously loaded audio clip by name (ID 0 if not found).
        static AudioClip GetAudioClipByName(const std::string& name);



        // --- Unloading methods ---

        /// Unloads a model and releases its slot.
        static void UnloadModel(Model model);
        /// Unloads a static mesh and releases its resources.
        static void UnloadMesh(Mesh mesh);
        /// Unloads a skinned mesh and releases its resources.
        static void UnloadSkinnedMesh(SkinnedMesh mesh);
        /// Unloads a texture and releases its resources.
        static void UnloadTexture(Texture texture);
        /// Unloads a font and releases its resources.
        static void UnloadFont(Font font);
        /// Unloads a shader and releases its resources.
        static void UnloadShader(Shader shader);
        /// Unloads an environment map and releases its resources.
        static void UnloadEnvironmentMap(EnvironmentMap env_map);
        /// Unloads a material and releases its slot.
        static void UnloadMaterial(Material material);
        /// Unloads an audio clip and releases its slot.
        static void UnloadAudioClip(AudioClip clip);



        // --- Texture Management ---

        /// Loads a 2D texture from `filepath` and caches it under `name`.
        static Texture LoadTexture(const std::string& name, const std::string& filepath);
        /// Loads a cubemap texture from six face image files and caches it under `name`.
        static Texture LoadCubemapTexture(const std::string& name, const std::string& right, const std::string& left, const std::string& top, const std::string& bottom, const std::string& front, const std::string& back);
        /// Loads an environment map from an equirectangular HDR/image file.
        static EnvironmentMap LoadEnvironmentMap(const std::string& filepath);
        /// Builds and caches an environment map from six skybox face image files under `name`.
        static EnvironmentMap LoadEnvironmentMapFromSkybox(const std::string& name, const std::string& right, const std::string& left, const std::string& top, const std::string& bottom, const std::string& front, const std::string& back);
        /// Creates and caches a 1x1 solid-color texture under `name`.
        static Texture CreateSolidColorTexture(const std::string& name, Prism::Color color);
        /// Loads and bakes a TrueType font at `pixel_height` pixels under `name`.
        static Font LoadFont(const std::string& name, const std::string& filepath, float pixel_height = 64.0f);
        /// Loads a bitmap font at `pixel_height` pixels under `name`.
        static Font LoadFontBitmap(const std::string& name, const std::string& filepath, float pixel_height = 32.0f);



        // --- Dynamic Meshes ---

        /// Allocates a mutable mesh buffer sized for up to `max_vertices` and `max_indices`.
        static Mesh CreateDynamicMesh(uint32_t max_vertices, uint32_t max_indices);
        /// Replaces the vertex and index data of a dynamic mesh.
        static void UpdateDynamicMesh(Mesh mesh, Prism::Vertex3D* vertices, uint32_t vertex_count, uint32_t* indices, uint32_t index_count);



        // --- Material Management ---
        
        /// Creates a material under `name` initialized with `diffuse` and no normal map.
        static Material CreateMaterial(const std::string& name, Texture diffuse);
        /// Serializes `material` to `filepath` (returns false if uninitialized or invalid).
        static bool SaveMaterial(Material material, const std::string& filepath);



        // --- Built-In Assets ---
        
        /// Returns the shared built-in quad mesh.
        static Mesh GetBuiltinQuad();
        /// Returns the shared built-in cube mesh.
        static Mesh GetBuiltinCube();
        /// Returns the shared built-in sphere mesh.
        static Mesh GetBuiltinSphere();
        /// Returns the shared default fallback texture.
        static Texture GetDefaultTexture();



        /// Returns the raw C `AssetManager*` bound to this facade.
        static void* GetGlobalInstance();
    
    private:
        static void SetGlobalInstance(void* am_instance);
        friend class Engine;
        friend class Host;
    };
}