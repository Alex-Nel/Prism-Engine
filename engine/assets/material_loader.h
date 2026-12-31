#ifndef MATERIAL_LOADER_H
#define MATERIAL_LOADER_H


#include "asset_manager.h"


#ifdef __cplusplus
extern "C" {
#endif



/// Loads and caches a material from a strict v1 `.prismmat` JSON file, deduplicating by normalized path.
/// Rejects unknown/duplicate keys, trailing content, absolute shader/texture paths, and out-of-`[0, 1]` values.
/// Missing `name` defaults to the filename stem; missing/null `albedo` falls back to the default texture.
/// @return Cached material (rolling back newly created dependencies on failure), or NULL on error.
Material* MaterialLoader_Load(AssetManager* am, const char* filepath);

/// Serializes an active material to a v1 `.prismmat` JSON file with paths relative to `filepath`'s directory.
/// @note Shaders or textures without cached source paths (except `SolidColor_rrggbbaa`) serialize as `null`.
/// @return false on invalid arguments, inactive material, JSON failure, or incomplete write.
bool MaterialLoader_Save(AssetManager* am, Material* material, const char* filepath);



#ifdef __cplusplus
}
#endif


#endif // MATERIAL_LOADER_H