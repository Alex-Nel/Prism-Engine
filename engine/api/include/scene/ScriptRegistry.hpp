#pragma once

#include "Entity.hpp"
#include "Behavior.hpp"
#include <unordered_map>
#include <string>
#include <functional>
#include "PrismAPI.hpp"


// Forward decleration
struct cJSON;


namespace Prism
{
    /// Maps serialized script class names to factory functions for deserializing `Behavior` scripts.
    class PRISM_API ScriptRegistry
    {
    public:
        using Instantiator = std::function<Behavior*(Prism::Entity)>;
        static inline std::unordered_map<std::string, Instantiator> Factory;

        /// Registers behavior type `T` under `className` so it can be spawned during scene loading.
        template<typename T>
        static void Register(const std::string& className)
        {
            Factory[className] = [className](Prism::Entity e) -> Behavior* {
                T* script = e.AddScript<T>();
                script->script_name = className;
                return script;
            };
        }

        /// Spawns the script registered under `className` onto `e` and deserializes `json_data` (logs a warning if unregistered).
        static void SpawnFromJSON(Prism::Entity e, const std::string& className, struct cJSON* json_data);

        /// Removes all registered script factory entries.
        static void Clear();
    };
}