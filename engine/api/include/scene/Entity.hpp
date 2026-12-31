#pragma once

#include <string>
#include <cstdint>
#include <utility>
#include <vector>
#include "core/Math.hpp"
#include "AssetManager.hpp"
#include "Audio.hpp"
#include "PrismAPI.hpp"


namespace Prism
{
    // Forward declerations

    struct Ray;
    struct RaycastHit;

    struct Transform;
    struct MeshRendererComponent;
    struct SkinnedMeshRendererComponent;
    struct RigidbodyComponent;
    struct ColliderComponent;
    struct BoxColliderComponent;
    struct SphereColliderComponent;
    struct MeshColliderComponent;
    struct CameraComponent;
    struct LightComponent;
    struct AudioListenerComponent;
    struct AudioSourceComponent;
    struct AnimatorComponent;
    struct BoneAttachmentComponent;
    struct LineRendererComponent;
    struct SpriteRendererComponent;
    struct TextRendererComponent;
    struct ReflectionProbeComponent;
    struct UICanvasComponent;
    struct RectTransformComponent;
    struct UIImageComponent;
    struct UITextComponent;
    struct UIButtonComponent;



    /// Emission type of a `LightComponent`.
    enum class LightType
    {
        Directional = 0,
        Point = 1,
        Spot = 2
    };



    inline constexpr uint8_t DefaultLayer = 0;
    inline constexpr uint32_t DefaultLayerMask = 1u << 0;
    inline constexpr uint32_t AllLayersMask = 0xFFFFFFFF;



    namespace Detail
    {
        template<typename...>
        inline constexpr bool AlwaysFalse = false;

        template<typename T>
        struct EntityComponentAccess
        {
            static constexpr bool supported = false;
            static constexpr bool addable = false;
            static constexpr bool removable = false;
        };
    }



    /// Lightweight non-owning handle referencing an entity within a scene.
    class PRISM_API Entity
    {
    public:
        uint32_t id;      ///< Slot ID in the owning scene
        void* scene_ptr;  ///< Owning C `Scene*` pointer, or null if invalid.


        // --- Constructors ---

        /// Constructs an invalid entity handle (`id = 0`, `scene_ptr = nullptr`).
        Entity();
        Entity(uint32_t entity_id, void* scene);


        // --- Entity Lifecycle functions ---

        /// Returns whether this handle references a live entity slot in a valid scene.
        bool IsValid() const;
        /// Queues this entity and its subtree for destruction.
        void Destroy();
        /// Enables or disables this entity and updates hierarchy active flags.
        void SetActive(bool active);


        // --- Hierarchy Functions ---

        /// Reparents this entity under `parent` and disables any active `BoneAttachmentComponent`.
        void SetParent(Entity parent);
        /// Reparents this entity under `parent` and attaches it to `bone_name` if the parent has a matching animator bone.
        /// @note Always reparents even when the bone lookup fails.
        void SetParent(Entity parent, const char* bone_name, Prism::Matrix4 local_offset = Prism::Matrix4::Identity());
        Prism::Entity GetParent();
        /// Detaches this entity from its parent and disables any active `BoneAttachmentComponent`.
        void RemoveParent();
        void SetTag(const std::string& tag);
        std::string GetTag() const;
        bool CompareTag(const std::string& tag) const;
        /// Instantiates the mesh/material hierarchy of `model` as children of this entity.
        void AddModel(Prism::Model model);
        /// Returns child entities (capped at 1024 entries by a fixed internal stack buffer).
        std::vector<Prism::Entity> GetChildren(bool recursive = true);
        /// Searches descendants for the first entity with the given name (invalid entity if not found).
        Prism::Entity FindChildByName(const std::string& name) const;



        // --- Layer & Mask Functions ---

        /// Sets the entity's layer mask to the single bit for `layer_index`.
        void SetLayer(uint8_t layer_index);
        uint8_t GetLayer() const;
        void SetLayerMask(uint32_t mask);
        uint32_t GetLayerMask() const;
        void AddLayer(uint8_t layer_index);
        void RemoveLayer(uint8_t layer_index);
        bool HasLayer(uint8_t layer_index) const;
        void SetLayerRecursively(uint8_t layer_index);
        void SetLayerMaskRecursively(uint32_t mask);



        // --- Component Setters ---

        /// Assigns the entity's name and returns the stored name.
        std::string SetName(const std::string& name);
        /// Returns the entity's name, or `"Unknown"` if unavailable.
        std::string GetName();

    private:
        template<typename T>
        friend struct Detail::EntityComponentAccess;

        Prism::Transform* AddTransform();
        Prism::MeshRendererComponent* AddMeshRenderer();
        Prism::SkinnedMeshRendererComponent* AddSkinnedMeshRenderer();
        Prism::CameraComponent* AddCamera();
        Prism::LightComponent* AddLight();
        Prism::RigidbodyComponent* AddRigidbody();
        Prism::ColliderComponent* AddColliderBox();
        Prism::ColliderComponent* AddColliderBoxAuto();
        Prism::ColliderComponent* AddColliderSphere();
        Prism::ColliderComponent* AddColliderMesh();
        Prism::AudioListenerComponent* AddAudioListener();
        Prism::AudioSourceComponent* AddAudioSource();
        Prism::AnimatorComponent* AddAnimator();
        Prism::LineRendererComponent* AddLineRenderer();
        Prism::SpriteRendererComponent* AddSpriteRenderer();
        Prism::ReflectionProbeComponent* AddReflectionProbe();
        Prism::TextRendererComponent* AddTextRenderer();
        Prism::UICanvasComponent* AddUICanvas();
        Prism::RectTransformComponent* AddRectTransform();
        Prism::UIImageComponent* AddUIImage();
        Prism::UITextComponent* AddUIText();
        Prism::UIButtonComponent* AddUIButton();



        // --- Component Getters ---

        Prism::Transform* GetTransform();
        Prism::MeshRendererComponent* GetMeshRenderer();
        Prism::SkinnedMeshRendererComponent* GetSkinnedMeshRenderer();
        Prism::RigidbodyComponent* GetRigidbody();
        Prism::ColliderComponent* GetCollider();
        Prism::CameraComponent* GetCamera();
        Prism::LightComponent* GetLight();
        Prism::AudioListenerComponent* GetAudioListener();
        Prism::AudioSourceComponent* GetAudioSource();
        Prism::AnimatorComponent* GetAnimator();
        Prism::BoneAttachmentComponent* GetBoneAttachment();
        Prism::LineRendererComponent* GetLineRenderer();
        Prism::SpriteRendererComponent* GetSpriteRenderer();
        Prism::TextRendererComponent* GetTextRenderer();
        Prism::ReflectionProbeComponent* GetReflectionProbe();
        Prism::UICanvasComponent* GetUICanvas();
        Prism::RectTransformComponent* GetRectTransform();
        Prism::UIImageComponent* GetUIImage();
        Prism::UITextComponent* GetUIText();
        Prism::UIButtonComponent* GetUIButton();



        // --- Component Hierarchy Getters ---

        std::vector<Prism::Transform*> GetTransformsInChildren(bool recursive = true);
        std::vector<Prism::MeshRendererComponent*> GetMeshRenderersInChildren(bool recursive = true);
        std::vector<Prism::SkinnedMeshRendererComponent*> GetSkinnedMeshRenderersInChildren(bool recursive = true);
        std::vector<Prism::RigidbodyComponent*> GetRigidbodiesInChildren(bool recursive = true);
        std::vector<Prism::ColliderComponent*> GetCollidersInChildren(bool recursive = true);
        std::vector<Prism::CameraComponent*> GetCamerasInChildren(bool recursive = true);
        std::vector<Prism::LightComponent*> GetLightsInChildren(bool recursive = true);
        std::vector<Prism::AudioListenerComponent*> GetAudioListenersInChildren(bool recursive = true);
        std::vector<Prism::AudioSourceComponent*> GetAudioSourcesInChildren(bool recursive = true);
        std::vector<Prism::AnimatorComponent*> GetAnimatorsInChildren(bool recursive = true);
        std::vector<Prism::BoneAttachmentComponent*> GetBoneAttachmentsInChildren(bool recursive = true);
        std::vector<Prism::LineRendererComponent*> GetLineRenderersInChildren(bool recursive = true);
        std::vector<Prism::SpriteRendererComponent*> GetSpriteRenderersInChildren(bool recursive = true);
        std::vector<Prism::TextRendererComponent*> GetTextRenderersInChildren(bool recursive = true);
        std::vector<Prism::ReflectionProbeComponent*> GetReflectionProbesInChildren(bool recursive = true);
        std::vector<Prism::UICanvasComponent*> GetUICanvasesInChildren(bool recursive = true);
        std::vector<Prism::RectTransformComponent*> GetRectTransformsInChildren(bool recursive = true);
        std::vector<Prism::UIImageComponent*> GetUIImagesInChildren(bool recursive = true);
        std::vector<Prism::UITextComponent*> GetUITextsInChildren(bool recursive = true);
        std::vector<Prism::UIButtonComponent*> GetUIButtonsInChildren(bool recursive = true);



        Prism::Transform* GetTransformInParent();
        Prism::MeshRendererComponent* GetMeshRendererInParent();
        Prism::SkinnedMeshRendererComponent* GetSkinnedMeshRendererInParent();
        Prism::RigidbodyComponent* GetRigidbodyInParent();
        Prism::ColliderComponent* GetColliderInParent();
        Prism::CameraComponent* GetCameraInParent();
        Prism::LightComponent* GetLightInParent();
        Prism::AudioListenerComponent* GetAudioListenerInParent();
        Prism::AudioSourceComponent* GetAudioSourceInParent();
        Prism::AnimatorComponent* GetAnimatorInParent();
        Prism::BoneAttachmentComponent* GetBoneAttachmentInParent();
        Prism::LineRendererComponent* GetLineRendererInParent();
        Prism::SpriteRendererComponent* GetSpriteRendererInParent();
        Prism::TextRendererComponent* GetTextRendererInParent();
        Prism::ReflectionProbeComponent* GetReflectionProbeInParent();
        Prism::UICanvasComponent* GetUICanvasInParent();
        Prism::RectTransformComponent* GetRectTransformInParent();
        Prism::UIImageComponent* GetUIImageInParent();
        Prism::UITextComponent* GetUITextInParent();
        Prism::UIButtonComponent* GetUIButtonInParent();



        // --- Component Removers ---

        void RemoveMeshRenderer();
        void RemoveSkinnedMeshRenderer();
        void RemoveRigidbody();
        void RemoveCollider();
        void RemoveCamera();
        void RemoveLight();
        void RemoveAudioListener();
        void RemoveAudioSource();
        void RemoveAnimator();
        void RemoveLineRenderer();
        void RemoveSpriteRenderer();
        void RemoveTextRenderer();
        void RemoveReflectionProbe();
        void RemoveUICanvas();
        void RemoveRectTransform();
        void RemoveUIImage();
        void RemoveUIText();
        void RemoveUIButton();



    public:
        // --- Generic Component API ---

        /// Adds a supported built-in component and returns a pointer to it.
        /// @note `AddComponent<BoxColliderComponent>()` auto-sizes from the entity's mesh bounds.
        template<typename T>
        T* AddComponent();

        /// Returns the requested component, or null if the entity does not have it.
        template<typename T>
        T* GetComponent();

        /// Returns whether an entity has a specific component.
        template<typename T>
        bool HasComponent();

        /// Returns matching components on child entities, optionally including this entity when `include_self` is true.
        template<typename T>
        std::vector<T*> GetComponentsInChildren(bool recursive = true, bool include_self = false);

        /// Walks up parent entities (excluding self) and returns the first matching component, or null.
        template<typename T>
        T* GetComponentInParent();

        /// Removes a supported removable built-in component.
        template<typename T>
        void RemoveComponent();



        // --- Utility functions ---

        /// Looks up an entity by name in `Scene::GetActive()` (invalid entity if no active scene or not found).
        static Entity Find(const std::string& name);



        // --- Custom script getters/setters (implemented in Behavior.hpp) ---

        /// Allocates and attaches a new behavior script of type `T` (implemented in `Behavior.hpp`).
        template<typename T>
        T* AddScript();

        /// Returns the first attached script of type `T`, or null (implemented in `Behavior.hpp`).
        template<typename T>
        T* GetScript();

        /// Removes and deletes the first attached script of type `T` (implemented in `Behavior.hpp`).
        template<typename T>
        void RemoveScript();

        /// Removes and deletes a specific attached script instance (implemented in `Behavior.hpp`).
        template<typename T>
        void RemoveScript(T* specific_instance);

        /// Returns the first matching script of type `T` from each child entity (implemented in `Behavior.hpp`).
        template<typename T>
        std::vector<T*> GetScriptsInChildren(bool recursive = true);

        /// Returns the first matching script of type `T` on an ancestor entity (implemented in `Behavior.hpp`).
        template<typename T>
        T* GetScriptInParent();
    };





    // Maps public component types to the existing named Entity API.
    namespace Detail
    {
        template<>
        struct PRISM_API EntityComponentAccess<Transform>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = true;
            static constexpr bool removable = false;

            static Transform* Get(Entity& entity) { return entity.GetTransform(); }
            static Transform* Add(Entity& entity) { return entity.AddTransform(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<MeshRendererComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = true;
            static constexpr bool removable = true;

            static MeshRendererComponent* Get(Entity& entity) { return entity.GetMeshRenderer(); }
            static MeshRendererComponent* Add(Entity& entity) { return entity.AddMeshRenderer(); }
            static void Remove(Entity& entity) { entity.RemoveMeshRenderer(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<SkinnedMeshRendererComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = true;
            static constexpr bool removable = true;

            static SkinnedMeshRendererComponent* Get(Entity& entity) { return entity.GetSkinnedMeshRenderer(); }
            static SkinnedMeshRendererComponent* Add(Entity& entity) { return entity.AddSkinnedMeshRenderer(); }
            static void Remove(Entity& entity) { entity.RemoveSkinnedMeshRenderer(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<RigidbodyComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = true;
            static constexpr bool removable = true;

            static RigidbodyComponent* Get(Entity& entity) { return entity.GetRigidbody(); }
            static RigidbodyComponent* Add(Entity& entity) { return entity.AddRigidbody(); }
            static void Remove(Entity& entity) { entity.RemoveRigidbody(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<ColliderComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = false;
            static constexpr bool removable = true;

            static ColliderComponent* Get(Entity& entity) { return entity.GetCollider(); }
            static void Remove(Entity& entity) { entity.RemoveCollider(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<BoxColliderComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = true;
            static constexpr bool removable = true;

            static BoxColliderComponent* Get(Entity& entity);
            static BoxColliderComponent* Add(Entity& entity);
            static void Remove(Entity& entity) { entity.RemoveCollider(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<SphereColliderComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = true;
            static constexpr bool removable = true;

            static SphereColliderComponent* Get(Entity& entity);
            static SphereColliderComponent* Add(Entity& entity);
            static void Remove(Entity& entity) { entity.RemoveCollider(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<MeshColliderComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = true;
            static constexpr bool removable = true;

            static MeshColliderComponent* Get(Entity& entity);
            static MeshColliderComponent* Add(Entity& entity);
            static void Remove(Entity& entity) { entity.RemoveCollider(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<CameraComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = true;
            static constexpr bool removable = true;

            static CameraComponent* Get(Entity& entity) { return entity.GetCamera(); }
            static CameraComponent* Add(Entity& entity) { return entity.AddCamera(); }
            static void Remove(Entity& entity) { entity.RemoveCamera(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<LightComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = true;
            static constexpr bool removable = true;

            static LightComponent* Get(Entity& entity) { return entity.GetLight(); }
            static LightComponent* Add(Entity& entity) { return entity.AddLight(); }
            static void Remove(Entity& entity) { entity.RemoveLight(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<AudioListenerComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = true;
            static constexpr bool removable = true;

            static AudioListenerComponent* Get(Entity& entity) {return entity.GetAudioListener(); }
            static AudioListenerComponent* Add(Entity& entity) {return entity.AddAudioListener(); }
            static void Remove(Entity& entity)                 {entity.RemoveAudioListener(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<AudioSourceComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = true;
            static constexpr bool removable = true;

            static AudioSourceComponent* Get(Entity& entity) { return entity.GetAudioSource(); }
            static AudioSourceComponent* Add(Entity& entity) { return entity.AddAudioSource(); }
            static void Remove(Entity& entity) { entity.RemoveAudioSource(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<AnimatorComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = true;
            static constexpr bool removable = true;

            static AnimatorComponent* Get(Entity& entity) { return entity.GetAnimator(); }
            static AnimatorComponent* Add(Entity& entity) { return entity.AddAnimator(); }
            static void Remove(Entity& entity) { entity.RemoveAnimator(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<BoneAttachmentComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = false;
            static constexpr bool removable = false;

            static BoneAttachmentComponent* Get(Entity& entity) { return entity.GetBoneAttachment(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<LineRendererComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = true;
            static constexpr bool removable = true;

            static LineRendererComponent* Get(Entity& entity) { return entity.GetLineRenderer(); }
            static LineRendererComponent* Add(Entity& entity) { return entity.AddLineRenderer(); }
            static void Remove(Entity& entity) { entity.RemoveLineRenderer(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<SpriteRendererComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = true;
            static constexpr bool removable = true;

            static SpriteRendererComponent* Get(Entity& entity) { return entity.GetSpriteRenderer(); }
            static SpriteRendererComponent* Add(Entity& entity) { return entity.AddSpriteRenderer(); }
            static void Remove(Entity& entity) { entity.RemoveSpriteRenderer(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<TextRendererComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = true;
            static constexpr bool removable = true;
            static TextRendererComponent* Get(Entity& entity) { return entity.GetTextRenderer(); }
            static TextRendererComponent* Add(Entity& entity) { return entity.AddTextRenderer(); }
            static void Remove(Entity& entity) { entity.RemoveTextRenderer(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<ReflectionProbeComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = true;
            static constexpr bool removable = true;

            static ReflectionProbeComponent* Get(Entity& entity) { return entity.GetReflectionProbe(); }
            static ReflectionProbeComponent* Add(Entity& entity) { return entity.AddReflectionProbe(); }
            static void Remove(Entity& entity) { entity.RemoveReflectionProbe(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<UICanvasComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = true;
            static constexpr bool removable = true;

            static UICanvasComponent* Get(Entity& entity) { return entity.GetUICanvas(); }
            static UICanvasComponent* Add(Entity& entity) { return entity.AddUICanvas(); }
            static void Remove(Entity& entity) { entity.RemoveUICanvas(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<RectTransformComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = true;
            static constexpr bool removable = true;

            static RectTransformComponent* Get(Entity& entity) { return entity.GetRectTransform(); }
            static RectTransformComponent* Add(Entity& entity) { return entity.AddRectTransform(); }
            static void Remove(Entity& entity) { entity.RemoveRectTransform(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<UIImageComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = true;
            static constexpr bool removable = true;

            static UIImageComponent* Get(Entity& entity) { return entity.GetUIImage(); }
            static UIImageComponent* Add(Entity& entity) { return entity.AddUIImage(); }
            static void Remove(Entity& entity) { entity.RemoveUIImage(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<UITextComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = true;
            static constexpr bool removable = true;

            static UITextComponent* Get(Entity& entity) { return entity.GetUIText(); }
            static UITextComponent* Add(Entity& entity) { return entity.AddUIText(); }
            static void Remove(Entity& entity) { entity.RemoveUIText(); }
        };

        template<>
        struct PRISM_API EntityComponentAccess<UIButtonComponent>
        {
            static constexpr bool supported = true;
            static constexpr bool addable = true;
            static constexpr bool removable = true;

            static UIButtonComponent* Get(Entity& entity) { return entity.GetUIButton(); }
            static UIButtonComponent* Add(Entity& entity) { return entity.AddUIButton(); }
            static void Remove(Entity& entity) { entity.RemoveUIButton(); }
        };
    }





    template<typename T>
    T* Entity::AddComponent()
    {
        using Access = Detail::EntityComponentAccess<T>;

        if constexpr (!Access::supported) {
            static_assert(Detail::AlwaysFalse<T>, "T is not a supported built-in component type");
            return nullptr;
        }
        else if constexpr (!Access::addable) {
            static_assert(Detail::AlwaysFalse<T>, "This component cannot be added generically; use its named Entity Add function");
            return nullptr;
        }
        else {
            return Access::Add(*this);
        }
    }



    template<typename T>
    T* Entity::GetComponent()
    {
        using Access = Detail::EntityComponentAccess<T>;

        if constexpr (!Access::supported) {
            static_assert(Detail::AlwaysFalse<T>, "T is not a supported built-in component type");
            return nullptr;
        }
        else {
            return Access::Get(*this);
        }
    }



    template<typename T>
    bool Entity::HasComponent()
    {
        return GetComponent<T>() != nullptr;
    }



    template<typename T>
    std::vector<T*> Entity::GetComponentsInChildren(bool recursive, bool include_self)
    {
        std::vector<T*> result;
        if (include_self)
        {
            if (T* component = this->GetComponent<T>())
                result.push_back(component);
        }
        
        std::vector<Entity> children = GetChildren(recursive);

        for (Entity& child : children)
        {
            if (T* component = child.GetComponent<T>())
                result.push_back(component);
        }

        return result;
    }



    template<typename T>
    T* Entity::GetComponentInParent()
    {
        Entity current = GetParent();

        while (current.IsValid())
        {
            if (T* component = current.GetComponent<T>())
                return component;

            current = current.GetParent();
        }

        return nullptr;
    }



    template<typename T>
    void Entity::RemoveComponent()
    {
        using Access = Detail::EntityComponentAccess<T>;

        if constexpr (!Access::supported) {
            static_assert(Detail::AlwaysFalse<T>, "T is not a supported built-in component type");
        }
        else if constexpr (!Access::removable) {
            static_assert(Detail::AlwaysFalse<T>, "This component cannot be removed generically");
        }
        else {
            Access::Remove(*this);
        }
    }

}
