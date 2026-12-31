#pragma once

#include "PrismAPI.hpp"
#include "Color.hpp"
#include <string>



namespace Prism
{

	// ==========================================
    // EnvironmentMap Wrapper
    // ==========================================

    /// Non-owning handle wrapping an environment map asset.
    class PRISM_API EnvironmentMap 
    {
    private:
        void* m_Handle;

    public:
        EnvironmentMap(void* raw_env = nullptr) : m_Handle(raw_env) {}

        void* GetRaw() const {
            return m_Handle;
        }

        bool IsValid() const {
            return m_Handle != nullptr;
        }
    };





	// ==========================================
    // Texture Wrapper
    // ==========================================

    /// Non-owning handle wrapping a texture asset.
    class PRISM_API Texture 
    {
    private:
        void* m_Handle;

    public:
        Texture(void* raw_tex = nullptr) : m_Handle(raw_tex) {}

        void* GetRaw() const {
            return m_Handle;
        }

        bool IsValid() const {
            return m_Handle != nullptr;
        }
    };





    // ==========================================
    // Shader Wrapper
    // ==========================================

    /// Non-owning handle wrapping a compiled shader asset.
    class PRISM_API Shader 
    {
    private:
        void* m_Handle;

    public:
        Shader(void* raw_shader = nullptr) : m_Handle(raw_shader) {}

        void* GetRaw() const {
            return m_Handle;
        }

        bool IsValid() const {
            return m_Handle != nullptr;
        }
    };





    // ==========================================
    // Material Wrapper
    // ==========================================

    /// Non-owning handle wrapping a PBR material asset; mutators immediately sync changes to the GPU.
    class PRISM_API Material
    {
    private:
        void* m_Handle;

    public:
        Material(void* raw_mat = nullptr) : m_Handle(raw_mat) {}

        /// Returns the underlying C `Material*` pointer.
        void* GetRaw() const {
            return m_Handle;
        }

        /// Returns whether this handle references a non-null material.
        bool IsValid() const {
            return m_Handle != nullptr;
        }


        // --- Setters for Material Properties ---

        /// Sets the material's albedo tint color (logs a warning if invalid).
        void SetTintColor(const Prism::Color& color);
        /// Converts a legacy shininess value to `roughness = clamp(sqrt(2 / (shininess + 2)), 0.04, 1.0)` (`1.0` if `shininess <= -2.0f`).
        void SetShininess(float shininess);
        /// Maps `strength` directly to metallic factor, clamped to `[0.0f, 1.0f]`.
        void SetSpecularStrength(float strength);
        /// Sets the metallic factor, clamped to `[0.0f, 1.0f]`.
        void SetMetallic(float metallic);
        /// Sets the roughness factor, clamped to `[0.0f, 1.0f]`.
        void SetRoughness(float roughness);
        /// Assigns the albedo texture (an invalid handle clears the slot).
        void SetAlbedoTexture(Prism::Texture albedo);
        /// Assigns the normal map texture (an invalid handle clears the slot).
        void SetNormalMap(Prism::Texture normal);
        /// Assigns the metallic map texture (an invalid handle clears the slot).
        void SetMetallicMap(Prism::Texture metallic);
        /// Assigns the roughness map texture (an invalid handle clears the slot).
        void SetRoughnessMap(Prism::Texture roughness);
        /// Assigns the ambient occlusion map texture (an invalid handle clears the slot).
        void SetAOMap(Prism::Texture ao);
        /// Assigns the custom shader pointer (may be invalid/null to clear).
        void SetShader(Prism::Shader shader);



        // --- Getters for Material Properties ---

        /// Returns the material name, or `""` if invalid.
        std::string GetName() const;
        /// Returns the albedo tint color, or opaque white if invalid.
        Prism::Color GetTintColor() const;
        /// Returns the metallic factor, or `0.0f` if invalid.
        float GetMetallic() const;
        /// Returns the roughness factor, or `0.0f` if invalid.
        float GetRoughness() const;
        Prism::Texture GetAlbedoTexture() const;
        Prism::Texture GetNormalMap() const;
        Prism::Texture GetMetallicMap() const;
        Prism::Texture GetRoughnessMap() const;
        Prism::Texture GetAOMap() const;
        Prism::Shader GetShader() const;
    };

}