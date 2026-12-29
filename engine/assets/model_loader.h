#ifndef MODEL_LOADER_H
#define MODEL_LOADER_H



#include <stdbool.h>
#include <stdint.h>
#include "asset_manager.h"





/// Supported 3D model file formats.
typedef enum ModelFormat
{
    MODEL_FORMAT_UNKNOWN = 0,
    MODEL_FORMAT_OBJ,
    MODEL_FORMAT_FBX,
    MODEL_FORMAT_STL,
    MODEL_FORMAT_GLTF,
    MODEL_FORMAT_GLB,
    MODEL_FORMAT_DAE
} ModelFormat;





/// Assimp import flags and capability profile for a model format.
typedef struct ModelFormatConfig
{
    ModelFormat format;
    const char* format_name;
    uint32_t assimp_flags;
    bool supports_skeletal_data;
    bool supports_materials;
    bool has_uvs;
} ModelFormatConfig;





// --- Detection and query functions ---

/// Detects the model format from `filepath`'s extension (case-insensitive), or `MODEL_FORMAT_UNKNOWN`.
ModelFormat ModelLoader_DetectFormat(const char* filepath);

/// Returns the import flags and capability profile for `format` (generic fallback for unknown formats).
ModelFormatConfig ModelLoader_GetFormatConfig(ModelFormat format);

/// Returns the human-readable display name for `format`.
const char* ModelLoader_GetFormatName(ModelFormat format);

/// Returns whether `format` is recognized (i.e. not `MODEL_FORMAT_UNKNOWN`).
bool ModelLoader_IsFormatSupported(ModelFormat format);

/// Imports a 3D model from disk via Assimp, uploading its meshes and resolving materials, skeleton, and animations.
/// @note Attempts a default Assimp import even for `MODEL_FORMAT_UNKNOWN`.
///       Static meshes bake their node's global transform only when the scene has no animations.
///       Skinned meshes inflate `local_bounds` by 2.0 from center.
/// @return Heap-allocated `Model*` (owned by caller / cached by `Asset_LoadModel`), or NULL on error.
Model* ModelLoader_Load(AssetManager* am, const char* name, const char* filepath);





#endif // MODEL_LOADER_H