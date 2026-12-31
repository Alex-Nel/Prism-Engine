#include "scene/Scene.hpp"
#include "AssetManager.hpp"


extern "C"
{
    #include "scene/scene.h"
}


namespace Prism
{
    // A pointer to the current active scene
    static ::Scene* GlobalActiveScene = nullptr;


    // --- Lifecycle ---

    Scene Scene::Create() {
        ::Scene* newScene = ::Scene_Create();
        ::Scene_SetAssetManager(newScene, static_cast<::AssetManager*>(Prism::AssetManager::GetGlobalInstance()));
        GlobalActiveScene = newScene;
        return Scene(newScene);
    }

    void Scene::Destroy() {
        if (m_RawScene) {
            if (m_RawScene == GlobalActiveScene)
                GlobalActiveScene = nullptr;
            ::Scene_Destroy(static_cast<::Scene*>(m_RawScene));
            m_RawScene = nullptr;
        }
    }

    Scene Scene::GetActive() {
        return Scene(GlobalActiveScene);
    }



    // --- Serialization ---
    
    bool Scene::Save(const std::string& filepath) {
        return ::Scene_Save(static_cast<::Scene*>(m_RawScene), filepath.c_str());
    }

    bool Scene::Load(const std::string& filepath) {
        return ::Scene_Load(static_cast<::Scene*>(m_RawScene), filepath.c_str());
    }



    // --- Entity Management ---
    
    Entity Scene::CreateEntity(const std::string& name) {
        ::Entity raw_e = ::Entity_Create(static_cast<::Scene*>(m_RawScene), name.c_str());
        return Entity(raw_e.id, raw_e.scene);
    }

    Entity Scene::GetEntityByName(const std::string& name) {
        ::Entity raw_e = ::Scene_GetEntity(static_cast<::Scene*>(m_RawScene), name.c_str());
        return Entity(raw_e.id, raw_e.scene);
    }

    uint32_t Scene::GetTotalEntityCount() {
        return ::Scene_GetTotalEntityCount(static_cast<::Scene*>(this->m_RawScene));
    }

    uint32_t Scene::GetActiveEntityCount() {
        return ::Scene_GetActiveEntityCount(static_cast<::Scene*>(this->m_RawScene));
    }

    std::vector<Prism::Entity> Scene::GetAllEntities() {
        std::vector<Prism::Entity> results;
        std::vector<::Entity> c_results(MAX_ENTITIES);
        uint32_t found_count = ::Scene_GetAllEntities(static_cast<::Scene*>(this->m_RawScene), c_results.data(), MAX_ENTITIES);

        results.reserve(found_count);
        for (uint32_t i = 0; i < found_count; i++)
            results.push_back(Prism::Entity(c_results[i].id, c_results[i].scene));

        return results;
    }

    std::vector<Prism::Entity> Scene::GetEntitiesWithTag(const std::string& tag) {
        std::vector<Prism::Entity> results;
        std::vector<::Entity> c_results(MAX_ENTITIES);
        uint32_t found_count = ::Scene_GetEntitiesWithTag(static_cast<::Scene*>(this->m_RawScene), tag.c_str(), c_results.data(), MAX_ENTITIES);

        results.reserve(found_count);
        for (uint32_t i = 0; i < found_count; i++)
            results.push_back(Prism::Entity(c_results[i].id, c_results[i].scene));

        return results;
    }

    void Scene::SetMainCamera(Entity cameraEntity) {
        // Reconstruct the C entity to pass to the backend
        ::Entity raw_cam = { cameraEntity.id, static_cast<::Scene*>(cameraEntity.scene_ptr) };
        ::Scene_SetMainCamera(static_cast<::Scene*>(m_RawScene), raw_cam);
    }

    void Scene::SetGravity(Prism::Vector3 gravity) {
        ::Scene_SetGravity(static_cast<::Scene*>(m_RawScene), ::Vector3{gravity.x, gravity.y, gravity.z});
    }

    Vector3 Scene::GetGravity() {
        ::Vector3 gravity = ::Scene_GetGravity(static_cast<::Scene*>(m_RawScene));
        return Prism::Vector3(gravity.x, gravity.y, gravity.z);
    }

    void Scene::SetEnvironmentMap(Prism::EnvironmentMap env_map) {
        ::EnvironmentMap* c_env = static_cast<::EnvironmentMap*>(env_map.GetRaw());

        if (!c_env) {
            Debug_Error("Failed to set environment map");
            return;
        }

        ::Scene_SetEnvironmentMap(static_cast<::Scene*>(m_RawScene), c_env);
    }

    void Scene::RemoveEnvironmentMap() {
        ::Scene_RemoveEnvironmentMap(static_cast<::Scene*>(m_RawScene));
    }

    void Scene::SetExposure(float exposure) {
        ::Scene_SetExposure(static_cast<::Scene*>(m_RawScene), exposure);
    }

    float Scene::GetExposure() {
        return ::Scene_GetExposure(static_cast<::Scene*>(m_RawScene));
    }

    void Scene::SetBackgroundColor(Prism::Color color) {
        ::Scene* c_scene = static_cast<::Scene*>(m_RawScene);

        c_scene->background_color = ::Color{color.r, color.g, color.b, color.a};
        c_scene->has_env_map = false;
    }

    void Scene::SetGlobalAmbientColor(Prism::Color color) {
        ::Color c_color = {color.r, color.g, color.b, color.a};
        static_cast<::Scene*>(m_RawScene)->ambient_color = c_color;
    }

    void Scene::SetGlobalAmbientIllumination(float illumination) {
        static_cast<::Scene*>(m_RawScene)->ambient_illumination = illumination;
    }

    Prism::Color Scene::GetGlobalAmbientColor() {
        ::Scene* c_scene = static_cast<::Scene*>(m_RawScene);
        ::Color c_color = c_scene->ambient_color;
        return Prism::Color(c_color.r, c_color.g, c_color.b, c_color.a);
    }

    float Scene::GetGlobalAmbientIllumination() {
        return static_cast<::Scene*>(m_RawScene)->ambient_illumination;
    }



    // --- Physics & Raycasting ---
    
    bool Scene::Raycast(const Ray ray, float maxDistance, RaycastHit& outHit, bool hit_triggers, CollisionMask collisionMask) {
        ::RaycastHit raw_hit;
        ::Ray c_ray = {
            {ray.origin.x, ray.origin.y, ray.origin.z},
            {ray.direction.x, ray.direction.y, ray.direction.z}
        };

        bool hit = ::Scene_Raycast(static_cast<::Scene*>(m_RawScene), c_ray, maxDistance, &raw_hit, static_cast<::CollisionMask>(collisionMask), hit_triggers);
        outHit.hit = hit;
        
        if (hit)
        {
            outHit.point = Vector3(raw_hit.point.x, raw_hit.point.y, raw_hit.point.z);
            outHit.normal = Vector3(raw_hit.normal.x, raw_hit.normal.y, raw_hit.normal.z);
            outHit.distance = raw_hit.distance;
            outHit.entity = Entity(raw_hit.entity_id, m_RawScene); // Map the C entity back to a C++ Entity
        }

        return hit;
    }

    int Scene::RaycastAll(const Ray ray, float maxDistance, RaycastHit* outHits, int maxHits, bool hit_triggers, CollisionMask collisionMask) {
        if (!outHits || maxHits <= 0)
            return 0;

        // Create a temporary array for the backend
        std::vector<::RaycastHit> raw_hits(static_cast<size_t>(maxHits));
        ::Ray c_ray = {
            {ray.origin.x, ray.origin.y, ray.origin.z},
            {ray.direction.x, ray.direction.y, ray.direction.z}
        };
        
        int hit_count = ::Scene_RaycastAll(static_cast<::Scene*>(m_RawScene), c_ray, maxDistance, raw_hits.data(), maxHits, static_cast<::CollisionMask>(collisionMask), hit_triggers);
        
        // Map the results back to the user's array
        for (int i = 0; i < hit_count; i++)
        {
            outHits[i].hit = true;
            outHits[i].point = Vector3(raw_hits[i].point.x, raw_hits[i].point.y, raw_hits[i].point.z);
            outHits[i].normal = Vector3(raw_hits[i].normal.x, raw_hits[i].normal.y, raw_hits[i].normal.z);
            outHits[i].distance = raw_hits[i].distance;
            outHits[i].entity = Entity(raw_hits[i].entity_id, m_RawScene);
        }
        
        return hit_count;
    }
}