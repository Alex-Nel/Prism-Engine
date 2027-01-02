#ifndef RESOURCE_CORE_H
#define RESOURCE_CORE_H

#include <stdint.h>
#include <stdbool.h>
#include "color_core.h"



#define MAX_NAME_LENGTH 256



typedef struct { uint32_t id; } MeshHandle;
typedef struct { uint32_t id; } TextureHandle;
typedef struct { uint32_t id; } ShaderHandle;
typedef struct { uint32_t id; } MaterialHandle;
typedef struct { uint32_t id; } EnvironmentMapHandle;





// Identifies built-in engine primitives / fallback assets so serializers never confuse them with disk assets
typedef enum BuiltinAssetId
{
    BUILTIN_ASSET_NONE = 0,
    BUILTIN_ASSET_QUAD,
    BUILTIN_ASSET_CUBE,
    BUILTIN_ASSET_SPHERE,
    BUILTIN_ASSET_DEFAULT_TEXTURE
} BuiltinAssetId;





// Structure for a texture
typedef struct Texture
{
    char name[MAX_NAME_LENGTH];
    uint32_t id;
    bool active;
    BuiltinAssetId builtin_id;
    TextureHandle gpu_handle;
    int width, height, channels;
} Texture;





// Structure for a compiled shader
typedef struct Shader
{
    char name[MAX_NAME_LENGTH];
    uint32_t id;
    bool active;
    ShaderHandle gpu_handle;
} Shader;





// Structure for an environment map (IBL)
typedef struct EnvironmentMap
{
    char name[MAX_NAME_LENGTH];
    uint32_t id;
    bool active;
    EnvironmentMapHandle gpu_handle;
} EnvironmentMap;





// Properties for materials
typedef struct MaterialProperties
{
    Color albedo_tint;
    float metallic_factor;    // 0.0 = plastic,        1.0 = metal
    float roughness_factor;   // 0.0 = perfect mirror, 1.0 = rough
} MaterialProperties;





// Structure for a material
typedef struct Material
{
    char name[MAX_NAME_LENGTH];
    uint32_t id;
    bool active;
    
    Shader* shader;

    Texture* albedo_texture;
    Texture* normal_map;
    Texture* metallic_map;   // White = metal, Black = non-metal
    Texture* roughness_map;  // White = rough, Black = smooth
    Texture* ao_map;         // White = unoccluded (1.0), Black = occluded (0.0)

    MaterialProperties properties;
    
    MaterialHandle gpu_handle;
} Material;





#endif // RESOURCE_CORE_H