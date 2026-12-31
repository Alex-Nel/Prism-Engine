#pragma once

#include "Entity.hpp"
#include <type_traits>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>
#include "PrismAPI.hpp"


// Forward decleration
struct cJSON;


namespace Prism
{

    /// Base class for user-defined entity scripts attached via `Entity::AddScript<T>()`.
    /// Ownership transfers to the owning scene; instances are deleted after `OnDestroy()`.
    class PRISM_API Behavior
    {
    private:
        using PropertyPtr = std::variant<int*, float*, bool*, std::string*>;
        std::unordered_map<std::string, PropertyPtr> m_Properties;   ///< Maps exposed property names to member addresses.

    protected:
        /// Registers a member variable pointer for automatic serialization (typically called in the constructor).
        template<typename T>
        void ExposeVariable(const std::string& name, T* variable_ptr) {
            m_Properties[name] = variable_ptr;
        }

    public:
        Prism::Entity entity;     ///< Entity this behavior is attached to.
        std::string script_name;  ///< Registered class name written during serialization.

        virtual ~Behavior() = default;



        // --- Lifecycle Callbacks ---
        
        /// Called once before the first update of this behavior.
        virtual void OnStart() {}
        
        /// Called once per frame while active.
        virtual void OnUpdate() {}

        /// Called once per fixed physics timestep while active.
        virtual void OnFixedUpdate() {}
        
        /// Called just before this behavior instance is deleted.
        virtual void OnDestroy() {}
        
        /// Called when the behavior or its entity becomes active.
        virtual void OnEnable() {}
        
        /// Called when the behavior or its entity becomes inactive.
        virtual void OnDisable() {}



        // --- Physics Callbacks ---
        
        // Triggers

        virtual void OnTriggerEnter(Entity other) {}
        virtual void OnTriggerStay(Entity other) {}
        virtual void OnTriggerExit(Entity other) {}

        // Solid Collisions
        
        virtual void OnCollisionEnter(Entity other) {}
        virtual void OnCollisionStay(Entity other) {}
        virtual void OnCollisionExit(Entity other) {}



        // --- UI Pointer Callbacks ---

        virtual void OnPointerEnter() {}
        virtual void OnPointerExit() {}
        virtual void OnPointerDown() {}
        virtual void OnPointerUp() {}
        virtual void OnPointerClick() {}



        // --- Automatic Serialization ---

        /// Writes `class_name` and exposed properties to `json`.
        void OnSerialize(struct cJSON* json);
        /// Reads exposed properties present in `json`.
        void OnDeserialize(struct cJSON* json);



        // --- Active Toggles ---

        void SetActive(bool active);
        bool IsActive();
    };




    // ==========================================
    // Internal Helpers
    // ==========================================
    
    PRISM_API void BindBehavior_Internal(uint32_t entity_id, void* scene_ptr, Behavior* instance);
    PRISM_API std::vector<Behavior*> GetAllBehaviors_Internal(uint32_t entity_id, void* scene_ptr);
    PRISM_API void UnbindBehavior_Internal(uint32_t entity_id, void* scene_ptr, void* instance);





    /// Allocates a new `T` behavior, attaches it to this entity (transferring ownership), and returns it.
    template<typename T>
    inline T* Entity::AddScript()
    {
        static_assert(std::is_base_of<Behavior, T>::value, "T must inherit from Prism::Behavior");

        // Make a new instance of the script
        T* instance = new T();
        instance->entity = *this;

        BindBehavior_Internal(this->id, this->scene_ptr, instance);

        return instance;
    }



    /// Returns the first attached script instance dynamically castable to `T`, or null if none.
    template<typename T>
    inline T* Entity::GetScript()
    {
        static_assert(std::is_base_of<Behavior, T>::value, "T must inherit from Prism::Behavior");

        // Returns a vector of Behaviors
        std::vector<Behavior*> all_scripts = GetAllBehaviors_Internal(this->id, this->scene_ptr);
        
        for (Behavior* base_behavior : all_scripts)
        {
            if (T* target_script = dynamic_cast<T*>(base_behavior))
            {
                return target_script;
            }
        }
        
        return nullptr;
    }



    /// Unbinds and destroys the first attached script instance of type `T`.
    template<typename T>
    inline void Entity::RemoveScript()
    {
        static_assert(std::is_base_of<Behavior, T>::value, "T must inherit from Prism::Behavior");

        // Find the script
        T* script = GetScript<T>();
        
        // Unbind it using the pointer
        if (script != nullptr)
        {
            UnbindBehavior_Internal(this->id, this->scene_ptr, script);
        }
    }



    /// Unbinds and destroys a specific script instance (no-op if null).
    template<typename T>
    inline void Entity::RemoveScript(T* specific_instance)
    {
        static_assert(std::is_base_of<Behavior, T>::value, "T must inherit from Prism::Behavior");

        if (specific_instance != nullptr)
        {
            UnbindBehavior_Internal(this->id, this->scene_ptr, specific_instance);
        }
    }



    /// Returns the first script of type `T` found on each child entity.
    /// @note Collects at most one matching script per child.
    template<typename T>
    inline std::vector<T*> Entity::GetScriptsInChildren(bool recursive)
    {
        std::vector<T*> result;
        std::vector<Prism::Entity> children = GetChildren(recursive);

        for (Prism::Entity& child : children)
        {
            T* script = child.GetScript<T>();
            if (script != nullptr) result.push_back(script);
        }
        return result;
    }



    /// Walks up parent entities (excluding self) and returns the first script of type `T`, or null.
    template<typename T>
    inline T* Entity::GetScriptInParent()
    {
        Prism::Entity current = this->GetParent();

        while (current.IsValid())
        {
            T* script = current.GetScript<T>();
            if (script != nullptr) return script;
            
            current = current.GetParent();
        }
        return nullptr;
    }

}