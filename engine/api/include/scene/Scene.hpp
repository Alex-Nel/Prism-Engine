#pragma once

#include "Entity.hpp"
#include "Components.hpp"
#include "PrismAPI.hpp"

namespace Prism
{

    /// Ray defined by world-space origin and direction.
    typedef struct Ray
    {
        Prism::Vector3 origin;
        Prism::Vector3 direction;
    } Ray;



    /// Hit result populated by `Scene::Raycast` and `Scene::RaycastAll`.
    struct RaycastHit
    {
        bool hit;   ///< True if this record represents a valid hit.
        Prism::Entity entity;
        Prism::Vector3 point;
        Prism::Vector3 normal;
        float distance;
    };



    /// Non-owning wrapper around a scene holding entities, physics, environment, and serialization state.
    class PRISM_API Scene
    {
    private:
        void* m_RawScene;

    public:
        Scene() : m_RawScene(nullptr) {}
        Scene(void* scene) : m_RawScene(scene) {}
        /// Returns the underlying C `Scene*` pointer.
        void* GetRaw() const { return m_RawScene; }



        // --- LIFECYCLE ---

        /// Allocates a new scene bound to the global `AssetManager` and sets it as `GetActive()`.
        static Scene Create();
        /// Destroys the underlying scene, frees its memory, and clears `GetActive()` if this was the active scene.
        void Destroy();
        /// Returns a wrapper to the last scene created via `Create()` (null if destroyed).
        static Scene GetActive();



        // --- Serialization ---
        
        bool Save(const std::string& filepath);
        bool Load(const std::string& filepath);



        // --- Entity Management ---
        
        Entity CreateEntity(const std::string& name);
        Entity GetEntityByName(const std::string& name);
        uint32_t GetTotalEntityCount();
        uint32_t GetActiveEntityCount();
        /// Returns all live entities in the scene.
        std::vector<Prism::Entity> GetAllEntities();
        /// Returns all entities matching `tag`.
        std::vector<Prism::Entity> GetEntitiesWithTag(const std::string& tag);
        void SetMainCamera(Entity cameraEntity);
        void SetGravity(Prism::Vector3 gravity);
        Vector3 GetGravity();
        /// Assigns the scene environment map (logs an error and returns early if invalid).
        void SetEnvironmentMap(Prism::EnvironmentMap env_map);
        void RemoveEnvironmentMap();
        void SetExposure(float exposure);
        float GetExposure();
        /// Sets the clear/background color and disables `has_env_map`.
        void SetBackgroundColor(Prism::Color color);
        void SetGlobalAmbientColor(Prism::Color color);
        void SetGlobalAmbientIllumination(float illumination);
        Prism::Color GetGlobalAmbientColor();
        float GetGlobalAmbientIllumination();


        
        // --- Physics & Raycasting ---
        
        /// Casts a ray against physics colliders, populating `outHit` (setting `outHit.hit`).
        /// @return True if a collider was hit within `maxDistance`.
        bool Raycast(const Prism::Ray ray, float maxDistance, RaycastHit& outHit, bool hit_triggers = false, CollisionMask collisionMask = CollisionMask::COLLISION_MASK_ALL);
        
        /// Casts a ray and writes up to `maxHits` hits into `outHits` (returns 0 if `outHits` is null or `maxHits <= 0`).
        /// @return Number of hits written.
        int RaycastAll(const Prism::Ray ray, float maxDistance, RaycastHit* outHits, int maxHits, bool hit_triggers = false, CollisionMask collisionMask = CollisionMask::COLLISION_MASK_ALL);
    };
}