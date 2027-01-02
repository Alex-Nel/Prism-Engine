#include "scene.h"
#include "core/io_core.h"
#include <cJSON/cJSON.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>





// --- Property Type Serialization Helpers ---

static cJSON* SaveVec2(Vector2 v)
{
    cJSON* arr = cJSON_CreateArray();
    cJSON_AddItemToArray(arr, cJSON_CreateNumber(v.x));
    cJSON_AddItemToArray(arr, cJSON_CreateNumber(v.y));
    return arr;
}

static cJSON* SaveVec3(Vector3 v)
{
    cJSON* arr = cJSON_CreateArray();
    cJSON_AddItemToArray(arr, cJSON_CreateNumber(v.x));
    cJSON_AddItemToArray(arr, cJSON_CreateNumber(v.y));
    cJSON_AddItemToArray(arr, cJSON_CreateNumber(v.z));
    return arr;
}

static cJSON* SaveQuat(Quaternion q)
{
    cJSON* arr = cJSON_CreateArray();
    cJSON_AddItemToArray(arr, cJSON_CreateNumber(q.x));
    cJSON_AddItemToArray(arr, cJSON_CreateNumber(q.y));
    cJSON_AddItemToArray(arr, cJSON_CreateNumber(q.z));
    cJSON_AddItemToArray(arr, cJSON_CreateNumber(q.w));
    return arr;
}

static cJSON* SaveMat4(Matrix4 m)
{
    float vals[16];
    Matrix4ToArray(m, vals);
    cJSON* arr = cJSON_CreateArray();
    for (int i = 0; i < 16; i++)
        cJSON_AddItemToArray(arr, cJSON_CreateNumber(vals[i]));
    return arr;
}

static cJSON* SaveColor(Color c)
{
    cJSON* arr = cJSON_CreateArray();
    cJSON_AddItemToArray(arr, cJSON_CreateNumber(c.r));
    cJSON_AddItemToArray(arr, cJSON_CreateNumber(c.g));
    cJSON_AddItemToArray(arr, cJSON_CreateNumber(c.b));
    cJSON_AddItemToArray(arr, cJSON_CreateNumber(c.a));
    return arr;
}

static Vector2 LoadVec2(cJSON* arr)
{
    if (!arr || cJSON_GetArraySize(arr) < 2)
        return (Vector2){0,0};

    return (Vector2){
        (float)cJSON_GetArrayItem(arr, 0)->valuedouble,
        (float)cJSON_GetArrayItem(arr, 1)->valuedouble
    };
}

static Vector3 LoadVec3(cJSON* arr)
{
    if (!arr || cJSON_GetArraySize(arr) < 3)
        return (Vector3){0,0,0};

    return (Vector3){
        cJSON_GetArrayItem(arr, 0)->valuedouble,
        cJSON_GetArrayItem(arr, 1)->valuedouble,
        cJSON_GetArrayItem(arr, 2)->valuedouble
    };
}

static Quaternion LoadQuat(cJSON* arr)
{
    if (!arr || cJSON_GetArraySize(arr) < 4)
        return (Quaternion){0,0,0,1};
    
    return (Quaternion){
        cJSON_GetArrayItem(arr, 0)->valuedouble,
        cJSON_GetArrayItem(arr, 1)->valuedouble,
        cJSON_GetArrayItem(arr, 2)->valuedouble,
        cJSON_GetArrayItem(arr, 3)->valuedouble
    };
}

static Color LoadColor(cJSON* arr)
{
    Color c = {1.0f, 1.0f, 1.0f, 1.0f}; // Default to solid white
    
    if (arr && cJSON_IsArray(arr) && cJSON_GetArraySize(arr) >= 3)
    {
        c.r = (float)cJSON_GetArrayItem(arr, 0)->valuedouble;
        c.g = (float)cJSON_GetArrayItem(arr, 1)->valuedouble;
        c.b = (float)cJSON_GetArrayItem(arr, 2)->valuedouble;
        
        // If it's a new save file, it has an alpha channel
        if (cJSON_GetArraySize(arr) >= 4)
            c.a = (float)cJSON_GetArrayItem(arr, 3)->valuedouble;
        // If it's an old save file that uses Vector3, default alpha to 1.0
        else
            c.a = 1.0f;
    }

    return c;
}

static Matrix4 LoadMat4(cJSON* arr)
{
    if (!arr || !cJSON_IsArray(arr) || cJSON_GetArraySize(arr) < 16)
        return Matrix4Identity();

    Matrix4 m;
    float vals[16];
    for (int i = 0; i < 16; i++)
        vals[i] = (float)cJSON_GetArrayItem(arr, i)->valuedouble;
    
    memcpy(&m, vals, sizeof(vals));
    return m;
}

static const char* GetJsonString(cJSON* obj, const char* key)
{
    if (!obj || !key)
        return NULL;

    cJSON* item = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (item && cJSON_IsString(item) && item->valuestring)
        return item->valuestring;
    
    return NULL;
}

static bool GetJsonBool(cJSON* obj, const char* key, bool fallback)
{
    if (!obj || !key)
        return fallback;
    
    cJSON* item = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (!item)
        return fallback;
    
    if (cJSON_IsBool(item))
        return cJSON_IsTrue(item);
    
    if (cJSON_IsNumber(item))
        return item->valueint != 0;
    
    return fallback;
}

static double GetJsonNumber(cJSON* obj, const char* key, double fallback)
{
    if (!obj || !key)
        return fallback;

    cJSON* item = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (item && cJSON_IsNumber(item))
        return item->valuedouble;
    
    return fallback;
}















// --- Built-in & Sub-Asset Reference Helpers ---

static const char* BuiltinIdToString(BuiltinAssetId id)
{
    switch (id)
    {
        case BUILTIN_ASSET_QUAD:            return "quad";
        case BUILTIN_ASSET_CUBE:            return "cube";
        case BUILTIN_ASSET_SPHERE:          return "sphere";
        case BUILTIN_ASSET_DEFAULT_TEXTURE: return "default_texture";
        default:                            return NULL;
    }
}



static void SaveTextureRef(cJSON* obj, const char* key, const char* builtin_key, const Texture* tex)
{
    if (!obj || !tex)
        return;

    const char* btag = BuiltinIdToString(tex->builtin_id);
    if (btag && builtin_key)
        cJSON_AddStringToObject(obj, builtin_key, btag);

    if (tex->name[0] != '\0')
        cJSON_AddStringToObject(obj, key, tex->name);
}



static Texture* LoadTextureRef(AssetManager* am, cJSON* obj, const char* key, const char* builtin_key)
{
    if (!am || !obj)
        return NULL;

    if (builtin_key)
    {
        const char* btag = GetJsonString(obj, builtin_key);
        if (btag && strcmp(btag, "default_texture") == 0)
            return Asset_GetDefaultTexture(am);
    }

    const char* name = GetJsonString(obj, key);
    return name ? Asset_GetTextureByName(am, name) : NULL;
}



static void SaveMeshRef(cJSON* obj, AssetManager* am, const Mesh* mesh, const SkinnedMesh* skinned)
{
    if (!obj)
        return;

    if (mesh)
    {
        const char* btag = BuiltinIdToString(mesh->builtin_id);
        if (btag)
            cJSON_AddStringToObject(obj, "mesh_builtin", btag);

        if (mesh->name[0] != '\0')
            cJSON_AddStringToObject(obj, "mesh_name", mesh->name);

        if (!btag && am)
        {
            uint32_t node_idx = 0;
            Model* owner = Asset_FindModelByMesh(am, mesh, NULL, &node_idx);
            if (owner)
            {
                cJSON_AddStringToObject(obj, "model_name", owner->name);
                cJSON_AddNumberToObject(obj, "model_mesh_index", node_idx);
            }
        }
    }
    else if (skinned)
    {
        if (skinned->name[0] != '\0')
            cJSON_AddStringToObject(obj, "mesh_name", skinned->name);

        if (am)
        {
            uint32_t node_idx = 0;
            Model* owner = Asset_FindModelByMesh(am, NULL, skinned, &node_idx);
            if (owner)
            {
                cJSON_AddStringToObject(obj, "model_name", owner->name);
                cJSON_AddNumberToObject(obj, "model_mesh_index", node_idx);
            }
        }
    }
}



static Mesh* LoadStaticMeshRef(AssetManager* am, cJSON* obj)
{
    if (!am || !obj)
        return NULL;

    const char* btag = GetJsonString(obj, "mesh_builtin");
    if (btag)
    {
        if (strcmp(btag, "quad") == 0)   return Asset_GetBuiltinQuad(am);
        if (strcmp(btag, "cube") == 0)   return Asset_GetBuiltinCube(am);
        if (strcmp(btag, "sphere") == 0) return Asset_GetBuiltinSphere(am);
    }

    const char* model_name = GetJsonString(obj, "model_name");
    cJSON* idx_json = cJSON_GetObjectItemCaseSensitive(obj, "model_mesh_index");
    if (model_name && idx_json && cJSON_IsNumber(idx_json))
    {
        Model* owner = Asset_GetModelByName(am, model_name);
        uint32_t idx = (uint32_t)idx_json->valueint;
        if (owner && idx < owner->node_count && !owner->nodes[idx].is_skinned && owner->nodes[idx].mesh)
            return owner->nodes[idx].mesh;
    }

    const char* mesh_name = GetJsonString(obj, "mesh_name");
    return mesh_name ? Asset_GetMeshByName(am, mesh_name) : NULL;
}



static SkinnedMesh* LoadSkinnedMeshRef(AssetManager* am, cJSON* obj)
{
    if (!am || !obj)
        return NULL;

    const char* model_name = GetJsonString(obj, "model_name");
    cJSON* idx_json = cJSON_GetObjectItemCaseSensitive(obj, "model_mesh_index");
    if (model_name && idx_json && cJSON_IsNumber(idx_json))
    {
        Model* owner = Asset_GetModelByName(am, model_name);
        uint32_t idx = (uint32_t)idx_json->valueint;
        if (owner && idx < owner->node_count && owner->nodes[idx].is_skinned && owner->nodes[idx].skinned_mesh)
            return owner->nodes[idx].skinned_mesh;
    }

    const char* mesh_name = GetJsonString(obj, "mesh_name");
    return mesh_name ? Asset_GetSkinnedMeshByName(am, mesh_name) : NULL;
}















// --- Material Serialization Helpers ---

static void SaveMaterialData(cJSON* comp_obj, Material* mat)
{
    if (!comp_obj || !mat)
        return;

    if (mat->name[0] != '\0')
        cJSON_AddStringToObject(comp_obj, "material_name", mat->name);
    
    cJSON* mat_obj = cJSON_AddObjectToObject(comp_obj, "material");
    if (mat->shader && mat->shader->name[0] != '\0')
        cJSON_AddStringToObject(mat_obj, "shader_name", mat->shader->name);
    
    cJSON_AddItemToObject(mat_obj, "albedo_tint", SaveColor(mat->properties.albedo_tint));
    cJSON_AddNumberToObject(mat_obj, "metallic_factor", mat->properties.metallic_factor);
    cJSON_AddNumberToObject(mat_obj, "roughness_factor", mat->properties.roughness_factor);
    
    SaveTextureRef(mat_obj, "albedo_texture", "albedo_builtin", mat->albedo_texture);
    if (mat->normal_map && mat->normal_map->name[0] != '\0')
        cJSON_AddStringToObject(mat_obj, "normal_map", mat->normal_map->name);
    if (mat->metallic_map && mat->metallic_map->name[0] != '\0')
        cJSON_AddStringToObject(mat_obj, "metallic_map", mat->metallic_map->name);
    if (mat->roughness_map && mat->roughness_map->name[0] != '\0')
        cJSON_AddStringToObject(mat_obj, "roughness_map", mat->roughness_map->name);
    if (mat->ao_map && mat->ao_map->name[0] != '\0')
        cJSON_AddStringToObject(mat_obj, "ao_map", mat->ao_map->name);
}



static bool TextureMatchesName(const Texture* tex, const char* expected_name)
{
    if (!expected_name || expected_name[0] == '\0')
        return tex == NULL;
    return tex != NULL && strcmp(tex->name, expected_name) == 0;
}



static bool MaterialMatchesJson(const Material* mat, cJSON* mat_obj)
{
    if (!mat || !mat_obj)
        return false;

    const char* shader_name = GetJsonString(mat_obj, "shader_name");
    if (!shader_name || shader_name[0] == '\0')
    {
        if (mat->shader != NULL)
            return false;
    }
    else if (!mat->shader || strcmp(mat->shader->name, shader_name) != 0)
    {
        return false;
    }
    
    const char* alb_builtin = GetJsonString(mat_obj, "albedo_builtin");
    if (alb_builtin && strcmp(alb_builtin, "default_texture") == 0)
    {
        if (!mat->albedo_texture || mat->albedo_texture->builtin_id != BUILTIN_ASSET_DEFAULT_TEXTURE)
            return false;
    }
    else
    {
        const char* alb_name = GetJsonString(mat_obj, "albedo_texture");
        if (alb_name && alb_name[0] != '\0')
        {
            if (!TextureMatchesName(mat->albedo_texture, alb_name))
                return false;
        }
    }

    if (!TextureMatchesName(mat->normal_map, GetJsonString(mat_obj, "normal_map")) ||
        !TextureMatchesName(mat->metallic_map, GetJsonString(mat_obj, "metallic_map")) ||
        !TextureMatchesName(mat->roughness_map, GetJsonString(mat_obj, "roughness_map")) ||
        !TextureMatchesName(mat->ao_map, GetJsonString(mat_obj, "ao_map")))
    {
        return false;
    }
    
    cJSON* tint_arr = cJSON_GetObjectItemCaseSensitive(mat_obj, "albedo_tint");
    if (tint_arr)
    {
        Color c = LoadColor(tint_arr);
        if (fabsf(mat->properties.albedo_tint.r - c.r) > 0.001f ||
            fabsf(mat->properties.albedo_tint.g - c.g) > 0.001f ||
            fabsf(mat->properties.albedo_tint.b - c.b) > 0.001f ||
            fabsf(mat->properties.albedo_tint.a - c.a) > 0.001f)
            return false;
    }

    float metallic = (float)GetJsonNumber(mat_obj, "metallic_factor", mat->properties.metallic_factor);
    float roughness = (float)GetJsonNumber(mat_obj, "roughness_factor", mat->properties.roughness_factor);
    if (fabsf(mat->properties.metallic_factor - metallic) > 0.001f ||
        fabsf(mat->properties.roughness_factor - roughness) > 0.001f)
        return false;

    return true;
}



static Material* LoadMaterialData(AssetManager* am, cJSON* comp_obj, bool create_if_empty)
{
    if (!am || !comp_obj)
        return NULL;

    const char* mat_name = GetJsonString(comp_obj, "material_name");
    cJSON* mat_obj = cJSON_GetObjectItemCaseSensitive(comp_obj, "material");
    
    // Reuse an existing pre-loaded / .prismmat / shared material when it matches
    if (mat_name && mat_name[0] != '\0')
    {
        Material* existing = Asset_GetMaterialByName(am, mat_name);
        if (existing)
        {
            if (!mat_obj || MaterialMatchesJson(existing, mat_obj))
                return existing;
        }
    }
    
    const char* legacy_tex_name = GetJsonString(comp_obj, "texture_name");
    cJSON* legacy_tint = cJSON_GetObjectItemCaseSensitive(comp_obj, "tint");
    
    if (!mat_obj && !mat_name && !legacy_tex_name && !legacy_tint && !create_if_empty)
        return NULL;
    
    Shader* shader = NULL;
    Texture* albedo = NULL;
    Texture* normal = NULL;
    Texture* metallic_map = NULL;
    Texture* roughness_map = NULL;
    Texture* ao_map = NULL;

    if (mat_obj)
    {
        const char* shader_name = GetJsonString(mat_obj, "shader_name");
        if (shader_name)
            shader = Asset_GetShaderByName(am, shader_name);
        albedo = LoadTextureRef(am, mat_obj, "albedo_texture", "albedo_builtin");
        const char* nrm_name = GetJsonString(mat_obj, "normal_map");
        if (nrm_name)
            normal = Asset_GetTextureByName(am, nrm_name);
        const char* met_name = GetJsonString(mat_obj, "metallic_map");
        if (met_name)
            metallic_map = Asset_GetTextureByName(am, met_name);
        const char* rgh_name = GetJsonString(mat_obj, "roughness_map");
        if (rgh_name)
            roughness_map = Asset_GetTextureByName(am, rgh_name);
        const char* ao_name = GetJsonString(mat_obj, "ao_map");
        if (ao_name)
            ao_map = Asset_GetTextureByName(am, ao_name);
    }

    if (!albedo && legacy_tex_name)
        albedo = Asset_GetTextureByName(am, legacy_tex_name);
    
    const char* created_name = (mat_name && mat_name[0] != '\0') ? mat_name : "Material";
    Material* mat = Asset_CreateMaterial(am, created_name, albedo, shader);
    if (!mat)
        return NULL;

    mat->normal_map = normal;
    mat->metallic_map = metallic_map;
    mat->roughness_map = roughness_map;
    mat->ao_map = ao_map;

    cJSON* tint = mat_obj ? cJSON_GetObjectItemCaseSensitive(mat_obj, "albedo_tint") : NULL;
    if (!tint)
        tint = legacy_tint;
    if (tint)
        mat->properties.albedo_tint = LoadColor(tint);
    
    double fallback_metal = GetJsonNumber(comp_obj, "shininess", mat->properties.metallic_factor);
    double fallback_rough = GetJsonNumber(comp_obj, "specular_strength", mat->properties.roughness_factor);
    mat->properties.metallic_factor = (float)(mat_obj ? GetJsonNumber(mat_obj, "metallic_factor", fallback_metal) : fallback_metal);
    mat->properties.roughness_factor = (float)(mat_obj ? GetJsonNumber(mat_obj, "roughness_factor", fallback_rough) : fallback_rough);
    
    Asset_SyncMaterialGPU(am, mat);
    return mat;
}















// --- Optional "assets" Header Helpers ---

typedef struct AssetRefTracker
{
    bool* tex;
    bool* shader;
    bool* mat;
    bool* model;
    bool* font;
    bool* env_map;
    bool* audio;
} AssetRefTracker;



static void MarkTextureRef(AssetManager* am, AssetRefTracker* tr, const Texture* tex)
{
    if (!am || !tr || !tex || !tex->active || tex->id >= MAX_CACHED_TEXTURES)
        return;

    if (am->texture_source_paths[tex->id])
        tr->tex[tex->id] = true;
}



static void MarkMaterialRef(AssetManager* am, AssetRefTracker* tr, const Material* mat)
{
    if (!am || !tr || !mat || !mat->active || mat->id >= MAX_MATERIALS)
        return;

    if (am->material_source_paths[mat->id])
    {
        tr->mat[mat->id] = true;
        return;
    }
    
    if (mat->shader && mat->shader->active && mat->shader->id < MAX_CACHED_SHADERS &&
        am->shader_vertex_paths[mat->shader->id] && am->shader_fragment_paths[mat->shader->id])
    {
        tr->shader[mat->shader->id] = true;
    }

    MarkTextureRef(am, tr, mat->albedo_texture);
    MarkTextureRef(am, tr, mat->normal_map);
    MarkTextureRef(am, tr, mat->metallic_map);
    MarkTextureRef(am, tr, mat->roughness_map);
    MarkTextureRef(am, tr, mat->ao_map);
}



static void MarkModelForMesh(AssetManager* am, AssetRefTracker* tr, const Mesh* mesh, const SkinnedMesh* skinned)
{
    if (!am || !tr || (!mesh && !skinned))
        return;

    for (uint32_t m = 0; m < am->model_count; m++)
    {
        Model* model = am->model_cache[m];
        if (!model || !am->model_source_paths[m])
            continue;

        for (uint32_t n = 0; n < model->node_count; n++)
        {
            if ((mesh && !model->nodes[n].is_skinned && model->nodes[n].mesh == mesh) || (skinned && model->nodes[n].is_skinned && model->nodes[n].skinned_mesh == skinned))
            {
                tr->model[m] = true;
                return;
            }
        }
    }
}



static void MarkModelPtr(AssetManager* am, AssetRefTracker* tr, const Model* model)
{
    if (!am || !tr || !model)
        return;

    for (uint32_t m = 0; m < am->model_count; m++)
    {
        if (am->model_cache[m] == model && am->model_source_paths[m])
        {
            tr->model[m] = true;
            return;
        }
    }
}



static void SaveAssetsHeader(cJSON* root, Scene* scene)
{
    AssetManager* am = scene->asset_manager;
    
    if (!am)
        return;

    AssetRefTracker tr = {
        .tex     = calloc(MAX_CACHED_TEXTURES, sizeof(bool)),
        .shader  = calloc(MAX_CACHED_SHADERS, sizeof(bool)),
        .mat     = calloc(MAX_MATERIALS, sizeof(bool)),
        .model   = calloc(MAX_CACHED_MODELS, sizeof(bool)),
        .font    = calloc(MAX_CACHED_FONTS, sizeof(bool)),
        .env_map = calloc(MAX_CACHED_TEXTURES, sizeof(bool)),
        .audio   = calloc(MAX_AUDIO_CLIPS, sizeof(bool))
    };
    
    if (!tr.tex || !tr.shader || !tr.mat || !tr.model || !tr.font || !tr.env_map || !tr.audio)
        goto cleanup;
    
    if (scene->has_env_map && scene->env_map && scene->env_map->active && scene->env_map->id < MAX_CACHED_TEXTURES && am->env_map_source_paths[scene->env_map->id])
        tr.env_map[scene->env_map->id] = true;

    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (!scene->is_active_in_hierarchy[i]) continue;
        if (scene->component_masks[i] == COMPONENT_NONE) continue;
        if (strcmp(scene->tags[i].tag, "EditorOnly") == 0) continue;

        uint32_t mask = scene->component_masks[i];
        if (mask & COMPONENT_MESH_RENDERER)
        {
            MeshRendererComponent* r = &scene->mesh_renderers[i];
            MarkModelForMesh(am, &tr, r->mesh, NULL);
            MarkMaterialRef(am, &tr, r->material);
        }

        if (mask & COMPONENT_SKINNED_MESH_RENDERER)
        {
            SkinnedMeshRendererComponent* r = &scene->skinned_mesh_renderers[i];
            MarkModelForMesh(am, &tr, NULL, r->mesh);
            MarkMaterialRef(am, &tr, r->material);
        }

        if (mask & COMPONENT_COLLIDER)
        {
            ColliderComponent* c = &scene->colliders[i];
            if (c->type == COLLIDER_MESH && c->mesh_ptr)
                MarkModelForMesh(am, &tr, c->mesh_ptr, NULL);
        }

        if (mask & COMPONENT_LINE_RENDERER)
        {
            MarkMaterialRef(am, &tr, scene->line_renderers[i].material);
        }

        if (mask & COMPONENT_SPRITE_RENDERER)
        {
            MarkMaterialRef(am, &tr, scene->sprite_renderers[i].material);
        }
        
        if (mask & COMPONENT_TEXT_RENDERER)
        {
            TextRendererComponent* text = &scene->text_renderers[i];
            if (text->scope.font && text->scope.font->active && text->scope.font->id < MAX_CACHED_FONTS &&
                am->font_source_paths[text->scope.font->id])
            {
                tr.font[text->scope.font->id] = true;
            }
            MarkMaterialRef(am, &tr, text->material);
        }

        if (mask & COMPONENT_UI_IMAGE)
        {
            MarkTextureRef(am, &tr, scene->ui_images[i].texture);
        }
        
        if (mask & COMPONENT_UI_TEXT)
        {
            Font* f = scene->ui_texts[i].font;
            if (f && f->active && f->id < MAX_CACHED_FONTS && am->font_source_paths[f->id])
                tr.font[f->id] = true;
        }
        
        if (mask & COMPONENT_ANIMATOR)
        {
            AnimatorComponent* anim = &scene->animators[i];
            MarkModelPtr(am, &tr, Asset_FindModelBySkeleton(am, anim->skeleton));
            MarkModelPtr(am, &tr, Asset_FindModelByAnimationClip(am, anim->current_clip, NULL));
        }
        
        if (mask & COMPONENT_AUDIO_SOURCE)
        {
            AudioClipHandle clip = scene->audio_sources[i].clip;
            if (clip.id != AUDIO_INVALID_HANDLE)
            {
                for (uint32_t a = 0; a < am->audio_count; a++)
                {
                    if (am->audio_cache[a].active && am->audio_cache[a].handle.id == clip.id &&
                        am->audio_cache[a].id < MAX_AUDIO_CLIPS && am->audio_source_paths[am->audio_cache[a].id])
                    {
                        tr.audio[a] = true;
                        break;
                    }
                }
            }
        }
    }

    cJSON* assets_obj = cJSON_CreateObject();
    bool has_any = false;



    cJSON* tex_arr = cJSON_CreateArray();
    for (uint32_t i = 0; i < am->texture_count; i++)
    {
        if (tr.tex[i] && am->texture_cache[i].active && am->texture_source_paths[i])
        {
            cJSON* e = cJSON_CreateObject();
            cJSON_AddStringToObject(e, "name", am->texture_cache[i].name);
            cJSON_AddStringToObject(e, "path", am->texture_source_paths[i]);
            cJSON_AddItemToArray(tex_arr, e);
        }
    
    }

    if (cJSON_GetArraySize(tex_arr) > 0)
    {
        cJSON_AddItemToObject(assets_obj, "textures", tex_arr);
        has_any = true;
    }
    else
        cJSON_Delete(tex_arr);



    cJSON* shd_arr = cJSON_CreateArray();
    for (uint32_t i = 0; i < am->shader_count; i++)
    {
        if (tr.shader[i] && am->shader_cache[i].active && am->shader_vertex_paths[i] && am->shader_fragment_paths[i])
        {
            cJSON* e = cJSON_CreateObject();
            cJSON_AddStringToObject(e, "name", am->shader_cache[i].name);
            cJSON_AddStringToObject(e, "vertex", am->shader_vertex_paths[i]);
            cJSON_AddStringToObject(e, "fragment", am->shader_fragment_paths[i]);
            cJSON_AddItemToArray(shd_arr, e);
        }
    }

    if (cJSON_GetArraySize(shd_arr) > 0)
    {
        cJSON_AddItemToObject(assets_obj, "shaders", shd_arr);
        has_any = true;
    }
    else
        cJSON_Delete(shd_arr);



    cJSON* mat_arr = cJSON_CreateArray();
    for (uint32_t i = 0; i < am->material_count; i++)
    {
        if (tr.mat[i] && am->material_cache[i].active && am->material_source_paths[i])
        {
            cJSON* e = cJSON_CreateObject();
            cJSON_AddStringToObject(e, "name", am->material_cache[i].name);
            cJSON_AddStringToObject(e, "path", am->material_source_paths[i]);
            cJSON_AddItemToArray(mat_arr, e);
        }
    }

    if (cJSON_GetArraySize(mat_arr) > 0)
    {
        cJSON_AddItemToObject(assets_obj, "materials", mat_arr);
        has_any = true;
    }
    else
        cJSON_Delete(mat_arr);



    cJSON* mod_arr = cJSON_CreateArray();
    for (uint32_t i = 0; i < am->model_count; i++)
    {
        if (tr.model[i] && am->model_cache[i] && am->model_source_paths[i])
        {
            cJSON* e = cJSON_CreateObject();
            cJSON_AddStringToObject(e, "name", am->model_cache[i]->name);
            cJSON_AddStringToObject(e, "path", am->model_source_paths[i]);
            cJSON_AddItemToArray(mod_arr, e);
        }
    }

    if (cJSON_GetArraySize(mod_arr) > 0)
    {
        cJSON_AddItemToObject(assets_obj, "models", mod_arr);
        has_any = true;
    }
    else
        cJSON_Delete(mod_arr);



    cJSON* fnt_arr = cJSON_CreateArray();
    for (uint32_t i = 0; i < am->font_count; i++)
    {
        if (tr.font[i] && am->font_cache[i].active && am->font_source_paths[i])
        {
            cJSON* e = cJSON_CreateObject();
            cJSON_AddStringToObject(e, "name", am->font_cache[i].name);
            cJSON_AddStringToObject(e, "path", am->font_source_paths[i]);
            cJSON_AddNumberToObject(e, "size", am->font_cache[i].size);
            cJSON_AddBoolToObject(e, "sdf", am->font_cache[i].is_sdf);
            cJSON_AddItemToArray(fnt_arr, e);
        }
    }

    if (cJSON_GetArraySize(fnt_arr) > 0)
    {
        cJSON_AddItemToObject(assets_obj, "fonts", fnt_arr);
        has_any = true;
    }
    else
        cJSON_Delete(fnt_arr);



    cJSON* env_arr = cJSON_CreateArray();
    for (uint32_t i = 0; i < am->env_map_count; i++)
    {
        if (tr.env_map[i] && am->env_map_cache[i].active && am->env_map_source_paths[i])
        {
            cJSON* e = cJSON_CreateObject();
            cJSON_AddStringToObject(e, "name", am->env_map_cache[i].name);
            cJSON_AddStringToObject(e, "path", am->env_map_source_paths[i]);
            cJSON_AddItemToArray(env_arr, e);
        }
    }

    if (cJSON_GetArraySize(env_arr) > 0)
    {
        cJSON_AddItemToObject(assets_obj, "env_maps", env_arr);
        has_any = true;
    }
    else
        cJSON_Delete(env_arr);



    cJSON* aud_arr = cJSON_CreateArray();
    for (uint32_t i = 0; i < am->audio_count; i++)
    {
        if (tr.audio[i] && am->audio_cache[i].active &&
            am->audio_cache[i].id < MAX_AUDIO_CLIPS && am->audio_source_paths[am->audio_cache[i].id])
        {
            cJSON* e = cJSON_CreateObject();
            cJSON_AddStringToObject(e, "name", am->audio_cache[i].name);
            cJSON_AddStringToObject(e, "path", am->audio_source_paths[am->audio_cache[i].id]);
            cJSON_AddItemToArray(aud_arr, e);
        }
    }

    if (cJSON_GetArraySize(aud_arr) > 0)
    {
        cJSON_AddItemToObject(assets_obj, "audio_clips", aud_arr);
        has_any = true;
    }
    else
        cJSON_Delete(aud_arr);


    if (has_any)
        cJSON_AddItemToObject(root, "assets", assets_obj);
    else
        cJSON_Delete(assets_obj);

cleanup:
    free(tr.tex);
    free(tr.shader);
    free(tr.mat);
    free(tr.model);
    free(tr.font);
    free(tr.env_map);
    free(tr.audio);
}





static void LoadAssetsHeader(AssetManager* am, cJSON* root)
{
    if (!am || !root)
        return;

    cJSON* assets_obj = cJSON_GetObjectItemCaseSensitive(root, "assets");
    if (!assets_obj || !cJSON_IsObject(assets_obj))
        return;

    cJSON* item = NULL;

    cJSON* textures = cJSON_GetObjectItemCaseSensitive(assets_obj, "textures");
    cJSON_ArrayForEach(item, textures)
    {
        const char* name = GetJsonString(item, "name");
        const char* path = GetJsonString(item, "path");
        if (name && path && !Asset_GetTextureByName(am, name))
            Asset_LoadTexture(am, name, path);
    }
    
    cJSON* shaders = cJSON_GetObjectItemCaseSensitive(assets_obj, "shaders");
    cJSON_ArrayForEach(item, shaders)
    {
        const char* name = GetJsonString(item, "name");
        const char* vert = GetJsonString(item, "vertex");
        const char* frag = GetJsonString(item, "fragment");
        if (name && vert && frag && !Asset_GetShaderByName(am, name))
            Asset_LoadShader(am, name, vert, frag);
    }

    cJSON* materials = cJSON_GetObjectItemCaseSensitive(assets_obj, "materials");
    cJSON_ArrayForEach(item, materials)
    {
        const char* name = GetJsonString(item, "name");
        const char* path = GetJsonString(item, "path");
        if (path && (!name || !Asset_GetMaterialByName(am, name)))
            Asset_LoadMaterial(am, path);
    }

    cJSON* models = cJSON_GetObjectItemCaseSensitive(assets_obj, "models");
    cJSON_ArrayForEach(item, models)
    {
        const char* name = GetJsonString(item, "name");
        const char* path = GetJsonString(item, "path");
        if (name && path && !Asset_GetModelByName(am, name))
            Asset_LoadModel(am, name, path);
    }

    cJSON* fonts = cJSON_GetObjectItemCaseSensitive(assets_obj, "fonts");
    cJSON_ArrayForEach(item, fonts)
    {
        const char* name = GetJsonString(item, "name");
        const char* path = GetJsonString(item, "path");
        float size = (float)GetJsonNumber(item, "size", 32.0);
        bool sdf = GetJsonBool(item, "sdf", true);

        if (name && path && !Asset_GetFontByName(am, name))
        {
            if (sdf)
                Asset_LoadFont(am, name, path, size);
            else
                Asset_LoadFontBitmap(am, name, path, size);
        }
    }

    cJSON* env_maps = cJSON_GetObjectItemCaseSensitive(assets_obj, "env_maps");
    cJSON_ArrayForEach(item, env_maps)
    {
        const char* name = GetJsonString(item, "name");
        const char* path = GetJsonString(item, "path");
        if (path && (!name || !Asset_GetEnvironmentMapByName(am, name)))
            Asset_LoadEnvironmentMap(am, path);
    }

    cJSON* audio_clips = cJSON_GetObjectItemCaseSensitive(assets_obj, "audio_clips");
    cJSON_ArrayForEach(item, audio_clips)
    {
        const char* name = GetJsonString(item, "name");
        const char* path = GetJsonString(item, "path");
        if (path && (!name || Asset_GetAudioClipByName(am, name).id == AUDIO_INVALID_HANDLE))
            Asset_LoadAudioClip(am, name, path);
    }
}















// Saves the current state of the scene to a JSON file
bool Scene_Save(Scene* scene, const char* filepath)
{
    if (!scene || !filepath || filepath[0] == '\0')
        return false;

    AssetManager* am = scene->asset_manager;

    // Create the root JSON Object
    cJSON* root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "scene_name", "Sample_Scene");

    cJSON_AddNumberToObject(root, "ambient_r", scene->ambient_color.r);
    cJSON_AddNumberToObject(root, "ambient_g", scene->ambient_color.g);
    cJSON_AddNumberToObject(root, "ambient_b", scene->ambient_color.b);
    cJSON_AddNumberToObject(root, "ambient_a", scene->ambient_color.a);

    cJSON_AddNumberToObject(root, "ambient_illumination", scene->ambient_illumination);
    cJSON_AddNumberToObject(root, "exposure", scene->exposure);
    cJSON_AddItemToObject(root, "background_color", SaveColor(scene->background_color));

    if (scene->main_camera_id != ENTITY_NONE)
        cJSON_AddNumberToObject(root, "main_camera_id", scene->main_camera_id);

    if (scene->has_env_map && scene->env_map && scene->env_map->name[0] != '\0')
        cJSON_AddStringToObject(root, "env_map_name", scene->env_map->name);

    // Optional asset manifest so scenes can auto-load declared files on Scene_Load
    SaveAssetsHeader(root, scene);

    // Create the "entities" array
    cJSON* entities_array = cJSON_AddArrayToObject(root, "entities");

    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        if (!scene->is_active_in_hierarchy[i]) continue;
        if (scene->component_masks[i] == COMPONENT_NONE) continue;
        if (strcmp(scene->tags[i].tag, "EditorOnly") == 0) continue;

        // Create an object for this entity
        cJSON* entity_obj = cJSON_CreateObject();
        cJSON_AddNumberToObject(entity_obj, "id", i);
        cJSON_AddBoolToObject(entity_obj, "active", scene->is_active_self[i]);
        cJSON_AddNumberToObject(entity_obj, "component_mask", scene->component_masks[i]);
        cJSON_AddNumberToObject(entity_obj, "layer_mask", scene->layer_masks[i]);

        // --- Save Names & Tags ---
        cJSON_AddStringToObject(entity_obj, "name", scene->names[i].name);
        if (scene->tags[i].tag[0] != '\0')
            cJSON_AddStringToObject(entity_obj, "tag", scene->tags[i].tag);

        // --- Save Parent Link ---
        if ((scene->component_masks[i] & COMPONENT_TRANSFORM) && scene->transforms[i].parent_id != ENTITY_NONE)
            cJSON_AddNumberToObject(entity_obj, "parent_id", scene->transforms[i].parent_id);


        // --- Save Transforms ---
        if (scene->component_masks[i] & COMPONENT_TRANSFORM)
        {
            Transform* t = &scene->transforms[i];
            cJSON* comp_obj = cJSON_AddObjectToObject(entity_obj, "transform");
            cJSON_AddItemToObject(comp_obj, "position", SaveVec3(t->local_position));
            cJSON_AddItemToObject(comp_obj, "rotation", SaveQuat(t->local_rotation));
            cJSON_AddItemToObject(comp_obj, "scale",    SaveVec3(t->local_scale));
        }


        // --- Save Cameras ---
        if (scene->component_masks[i] & COMPONENT_CAMERA)
        {
            CameraComponent* cam = &scene->cameras[i];
            cJSON* comp_obj = cJSON_AddObjectToObject(entity_obj, "camera");
            cJSON_AddBoolToObject(comp_obj, "active", cam->is_active);
            cJSON_AddNumberToObject(comp_obj, "fov", cam->fov);
            cJSON_AddNumberToObject(comp_obj, "nearZ", cam->nearZ);
            cJSON_AddNumberToObject(comp_obj, "farZ", cam->farZ);
            cJSON_AddNumberToObject(comp_obj, "culling_masks", cam->culling_masks);
            cJSON_AddNumberToObject(comp_obj, "render_order", cam->render_order);
            cJSON_AddNumberToObject(comp_obj, "clear_flags", (int)cam->clear_flags);
            cJSON_AddNumberToObject(comp_obj, "viewport_rect_x", cam->viewport_rect_x);
            cJSON_AddNumberToObject(comp_obj, "viewport_rect_y", cam->viewport_rect_y);
            cJSON_AddNumberToObject(comp_obj, "viewport_rect_width", cam->viewport_rect_width);
            cJSON_AddNumberToObject(comp_obj, "viewport_rect_height", cam->viewport_rect_height);
        }


        // --- Save Mesh Renderers ---
        if (scene->component_masks[i] & COMPONENT_MESH_RENDERER)
        {
            MeshRendererComponent* r = &scene->mesh_renderers[i];
            cJSON* comp_obj = cJSON_AddObjectToObject(entity_obj, "mesh_renderer");
            cJSON_AddBoolToObject(comp_obj, "active", r->is_active);
            cJSON_AddBoolToObject(comp_obj, "casts_shadows", r->casts_shadows);
            cJSON_AddBoolToObject(comp_obj, "receives_shadows", r->receives_shadows);

            SaveMeshRef(comp_obj, am, r->mesh, NULL);
            SaveMaterialData(comp_obj, r->material);
        }

        // --- Save Skinned Mesh Renderers ---
        if (scene->component_masks[i] & COMPONENT_SKINNED_MESH_RENDERER)
        {
            SkinnedMeshRendererComponent* r = &scene->skinned_mesh_renderers[i];
            cJSON* comp_obj = cJSON_AddObjectToObject(entity_obj, "skinned_mesh_renderer");
            cJSON_AddBoolToObject(comp_obj, "active", r->is_active);
            cJSON_AddBoolToObject(comp_obj, "casts_shadows", r->casts_shadows);
            cJSON_AddBoolToObject(comp_obj, "receives_shadows", r->receives_shadows);
            cJSON_AddNumberToObject(comp_obj, "root_animator_entity_id", r->root_animator_entity_id);

            SaveMeshRef(comp_obj, am, NULL, r->mesh);
            SaveMaterialData(comp_obj, r->material);
        }

        // --- Save Point Lights ---
        if (scene->component_masks[i] & COMPONENT_LIGHT)
        {
            LightComponent* l = &scene->lights[i];
            cJSON* comp_obj = cJSON_AddObjectToObject(entity_obj, "light");
            cJSON_AddBoolToObject(comp_obj, "active", l->is_active);
            cJSON_AddNumberToObject(comp_obj, "type", l->type);
            cJSON_AddItemToObject(comp_obj, "color", SaveColor(l->color));
            cJSON_AddNumberToObject(comp_obj, "intensity", l->intensity);
            cJSON_AddNumberToObject(comp_obj, "ambient_strength", l->ambient_strength);
            cJSON_AddNumberToObject(comp_obj, "constant", l->constant);
            cJSON_AddNumberToObject(comp_obj, "linear", l->linear);
            cJSON_AddNumberToObject(comp_obj, "quadratic", l->quadratic);
            cJSON_AddNumberToObject(comp_obj, "inner_cut_off", l->inner_cut_off);
            cJSON_AddNumberToObject(comp_obj, "outer_cut_off", l->outer_cut_off);
            cJSON_AddNumberToObject(comp_obj, "shadow_box_size", l->shadow_box_size);
            cJSON_AddNumberToObject(comp_obj, "shadow_cascade_count", l->shadow_cascade_count);
            cJSON_AddNumberToObject(comp_obj, "shadow_max_distance", l->shadow_max_distance);
            cJSON_AddNumberToObject(comp_obj, "cascade_split_lambda", l->cascade_split_lambda);
            cJSON_AddNumberToObject(comp_obj, "cascade_blend_fraction", l->cascade_blend_fraction);
            cJSON_AddBoolToObject(comp_obj, "casts_shadows", l->casts_shadows);
        }


        // --- Save Colliders ---
        if (scene->component_masks[i] & COMPONENT_COLLIDER)
        {
            ColliderComponent* c = &scene->colliders[i];
            cJSON* comp_obj = cJSON_AddObjectToObject(entity_obj, "collider");
            cJSON_AddNumberToObject(comp_obj, "type", c->type);
            cJSON_AddBoolToObject(comp_obj, "is_trigger", c->is_trigger);
            cJSON_AddBoolToObject(comp_obj, "is_convex", c->is_convex);
            cJSON_AddNumberToObject(comp_obj, "layer", c->collision_layer);
            cJSON_AddNumberToObject(comp_obj, "mask", c->collision_mask);

            if (c->type == COLLIDER_BOX)
                cJSON_AddItemToObject(comp_obj, "extents", SaveVec3(c->extents));
            else if (c->type == COLLIDER_SPHERE)
                cJSON_AddNumberToObject(comp_obj, "radius", c->radius);
            else if (c->type == COLLIDER_MESH && c->mesh_ptr)
            {
                SaveMeshRef(comp_obj, am, c->mesh_ptr, NULL);
                cJSON_AddItemToObject(comp_obj, "mesh_scale", SaveVec3(c->mesh_scale));
            }
        }


        // --- Save Rigidbodies ---
        if (scene->component_masks[i] & COMPONENT_RIGIDBODY)
        {
            RigidbodyComponent* rb = &scene->rigidbodies[i];
            cJSON* comp_obj = cJSON_AddObjectToObject(entity_obj, "rigidbody");
            cJSON_AddNumberToObject(comp_obj, "mass", rb->mass);
            cJSON_AddBoolToObject(comp_obj, "is_kinematic", rb->is_kinematic);
            cJSON_AddBoolToObject(comp_obj, "use_gravity", rb->use_gravity);
            cJSON_AddNumberToObject(comp_obj, "linear_drag", rb->linear_drag);
            cJSON_AddNumberToObject(comp_obj, "angular_drag", rb->angular_drag);
            cJSON_AddBoolToObject(comp_obj, "freeze_rot_x", rb->freeze_rot_x);
            cJSON_AddBoolToObject(comp_obj, "freeze_rot_y", rb->freeze_rot_y);
            cJSON_AddBoolToObject(comp_obj, "freeze_rot_z", rb->freeze_rot_z);
        }


        // --- Save Audio Listener ---
        if (scene->component_masks[i] & COMPONENT_AUDIO_LISTENER)
        {
            AudioListenerComponent* al = &scene->audio_listeners[i];
            cJSON* comp_obj = cJSON_AddObjectToObject(entity_obj, "audio_listener");
            cJSON_AddBoolToObject(comp_obj, "active", al->is_active);
        }


        // --- Save Audio Source ---
        if (scene->component_masks[i] & COMPONENT_AUDIO_SOURCE)
        {
            AudioSourceComponent* as = &scene->audio_sources[i];
            cJSON* comp_obj = cJSON_AddObjectToObject(entity_obj, "audio_source");
            cJSON_AddBoolToObject(comp_obj, "active", as->is_active);
            cJSON_AddNumberToObject(comp_obj, "volume", as->volume);
            cJSON_AddNumberToObject(comp_obj, "pitch", as->pitch);
            cJSON_AddBoolToObject(comp_obj, "loop", as->loop);
            cJSON_AddBoolToObject(comp_obj, "play_on_awake", as->play_on_awake);
            cJSON_AddBoolToObject(comp_obj, "is_spatial", as->is_spatial);
            cJSON_AddNumberToObject(comp_obj, "min_distance", as->min_distance);
            cJSON_AddNumberToObject(comp_obj, "max_distance", as->max_distance);

            if (as->clip.id != AUDIO_INVALID_HANDLE && am)
            {
                const char* clip_name = Asset_GetAudioClipName(am, as->clip);
                if (clip_name && clip_name[0] != '\0')
                    cJSON_AddStringToObject(comp_obj, "clip_name", clip_name);
            }
        }


        // --- Save Animator ---
        if (scene->component_masks[i] & COMPONENT_ANIMATOR)
        {
            AnimatorComponent* anim = &scene->animators[i];
            cJSON* comp_obj = cJSON_AddObjectToObject(entity_obj, "animator");
            cJSON_AddBoolToObject(comp_obj, "active", anim->is_active);
            cJSON_AddBoolToObject(comp_obj, "is_playing", anim->is_playing);
            cJSON_AddNumberToObject(comp_obj, "playback_speed", anim->playback_speed);
            cJSON_AddNumberToObject(comp_obj, "current_time_ticks", anim->current_time_ticks);
            if (anim->skeleton && am)
            {
                Model* skel_model = Asset_FindModelBySkeleton(am, anim->skeleton);
                if (skel_model)
                    cJSON_AddStringToObject(comp_obj, "model_name", skel_model->name);
            }
            if (anim->current_clip && am)
            {
                if (anim->current_clip->name[0] != '\0')
                    cJSON_AddStringToObject(comp_obj, "clip_name", anim->current_clip->name);
                uint32_t clip_idx = 0;
                Model* clip_model = Asset_FindModelByAnimationClip(am, anim->current_clip, &clip_idx);
                if (clip_model)
                {
                    cJSON_AddStringToObject(comp_obj, "clip_model_name", clip_model->name);
                    cJSON_AddNumberToObject(comp_obj, "clip_index", clip_idx);
                }
            }
        }


        // --- Save Bone Attachment ---
        if (scene->component_masks[i] & COMPONENT_BONE_ATTACHMENT)
        {
            BoneAttachmentComponent* ba = &scene->bone_attachments[i];
            cJSON* comp_obj = cJSON_AddObjectToObject(entity_obj, "bone_attachment");
            cJSON_AddBoolToObject(comp_obj, "active", ba->is_active);
            cJSON_AddNumberToObject(comp_obj, "target_bone_index", ba->target_bone_index);
            cJSON_AddItemToObject(comp_obj, "local_offset", SaveMat4(ba->local_offset));
        }


        // --- Save Line Renderer ---
        if (scene->component_masks[i] & COMPONENT_LINE_RENDERER)
        {
            LineRendererComponent* line = &scene->line_renderers[i];
            cJSON* comp_obj = cJSON_AddObjectToObject(entity_obj, "line_renderer");
            cJSON_AddBoolToObject(comp_obj, "active", line->is_active);
            cJSON_AddNumberToObject(comp_obj, "start_thickness", line->start_thickness);
            cJSON_AddNumberToObject(comp_obj, "end_thickness", line->end_thickness);
            cJSON_AddItemToObject(comp_obj, "color", SaveColor(line->color));
            cJSON_AddBoolToObject(comp_obj, "is_loop", line->is_loop);
            cJSON_AddBoolToObject(comp_obj, "use_world_space", line->use_world_space);

            cJSON* pts_arr = cJSON_AddArrayToObject(comp_obj, "points");
            uint32_t count = (line->point_count <= MAX_LINE_POINTS) ? line->point_count : MAX_LINE_POINTS;
            for (uint32_t p = 0; p < count; p++)
                cJSON_AddItemToArray(pts_arr, SaveVec3(line->points[p]));
            
            SaveMaterialData(comp_obj, line->material);
        }


        // --- Save Sprite Renderer ---
        if (scene->component_masks[i] & COMPONENT_SPRITE_RENDERER)
        {
            SpriteRendererComponent* sprite = &scene->sprite_renderers[i];
            cJSON* comp_obj = cJSON_AddObjectToObject(entity_obj, "sprite_renderer");
            cJSON_AddBoolToObject(comp_obj, "active", sprite->is_active);
            cJSON_AddItemToObject(comp_obj, "color", SaveColor(sprite->color));
            SaveMaterialData(comp_obj, sprite->material);
        }


        // --- Save Text Renderer ---
        if (scene->component_masks[i] & COMPONENT_TEXT_RENDERER)
        {
            TextRendererComponent* text = Entity_GetTextRenderer((Entity){i, scene});
            cJSON* comp_obj = cJSON_AddObjectToObject(entity_obj, "text_renderer");
            cJSON_AddBoolToObject(comp_obj, "active", text->is_active);
            cJSON_AddStringToObject(comp_obj, "text", text->scope.text);
            if (text->scope.font)
                cJSON_AddStringToObject(comp_obj, "font_name", text->scope.font->name);
            cJSON_AddItemToObject(comp_obj, "color", SaveColor(text->scope.color));
            cJSON_AddNumberToObject(comp_obj, "font_size", text->scope.font_size);
            cJSON_AddNumberToObject(comp_obj, "size_scale", text->size_scale);
            cJSON_AddNumberToObject(comp_obj, "horizontal_align", text->horizontal_align);
            cJSON_AddNumberToObject(comp_obj, "vertical_align", text->vertical_align);
            cJSON_AddBoolToObject(comp_obj, "lit", text->is_lit);
        }


        // --- Save Local IBL Probes ---
        if (scene->component_masks[i] & COMPONENT_REFLECTION_PROBE)
        {
            ReflectionProbeComponent* probe = &scene->reflection_probes[i];
            cJSON* comp_obj = cJSON_AddObjectToObject(entity_obj, "reflection_probe");
            cJSON_AddBoolToObject(comp_obj, "active", probe->is_active);
            cJSON_AddItemToObject(comp_obj, "box_extents", SaveVec3(probe->box_extents));
            cJSON_AddNumberToObject(comp_obj, "blend_distance", probe->blend_distance);
            cJSON_AddNumberToObject(comp_obj, "priority", probe->priority);
            cJSON_AddNumberToObject(comp_obj, "capture_resolution", probe->capture_resolution);
        }


        // --- Save UI Canvas ---
        if (scene->component_masks[i] & COMPONENT_UI_CANVAS)
        {
            UICanvasComponent* canvas = Entity_GetUICanvas((Entity){i, scene});
            cJSON* comp_obj = cJSON_AddObjectToObject(entity_obj, "ui_canvas");
            cJSON_AddBoolToObject(comp_obj, "active", canvas->is_active);
            cJSON_AddNumberToObject(comp_obj, "sort_order", canvas->sort_order);
            cJSON_AddNumberToObject(comp_obj, "scale_mode", canvas->scale_mode);
            cJSON_AddItemToObject(comp_obj, "reference_resolution", SaveVec2(canvas->reference_resolution));
            cJSON_AddNumberToObject(comp_obj, "match_width_or_height", canvas->match_width_or_height);
            cJSON_AddBoolToObject(comp_obj, "blocks_raycasts", canvas->blocks_raycasts);
        }


        // --- Save UI Rect Transform ---
        if (scene->component_masks[i] & COMPONENT_UI_RECT_TRANSFORM)
        {
            RectTransformComponent* rect = Entity_GetRectTransform((Entity){i, scene});
            cJSON* comp_obj = cJSON_AddObjectToObject(entity_obj, "rect_transform");
            cJSON_AddItemToObject(comp_obj, "anchor_min", SaveVec2(rect->anchor_min));
            cJSON_AddItemToObject(comp_obj, "anchor_max", SaveVec2(rect->anchor_max));
            cJSON_AddItemToObject(comp_obj, "pivot", SaveVec2(rect->pivot));
            cJSON_AddItemToObject(comp_obj, "size_delta", SaveVec2(rect->size_delta));
            cJSON_AddItemToObject(comp_obj, "anchored_position", SaveVec2(rect->anchored_position));
        }


        // --- Save UI image ---
        if (scene->component_masks[i] & COMPONENT_UI_IMAGE)
        {
            UIImageComponent* image = Entity_GetUIImage((Entity){i, scene});
            cJSON* comp_obj = cJSON_AddObjectToObject(entity_obj, "ui_image");
            cJSON_AddBoolToObject(comp_obj, "active", image->is_active);
            SaveTextureRef(comp_obj, "texture_name", "texture_builtin", image->texture);
            cJSON_AddItemToObject(comp_obj, "color", SaveColor(image->color));
            cJSON_AddBoolToObject(comp_obj, "raycast_target", image->raycast_target);
        }


        // --- Save UI Text ---
        if (scene->component_masks[i] & COMPONENT_UI_TEXT)
        {
            UITextComponent* text = Entity_GetUIText((Entity){i, scene});
            cJSON* comp_obj = cJSON_AddObjectToObject(entity_obj, "ui_text");
            cJSON_AddBoolToObject(comp_obj, "active", text->is_active);
            cJSON_AddStringToObject(comp_obj, "text", text->text);
            if (text->font)
                cJSON_AddStringToObject(comp_obj, "font_name", text->font->name);
            cJSON_AddItemToObject(comp_obj, "color", SaveColor(text->color));
            cJSON_AddNumberToObject(comp_obj, "alignment", text->alignment);
            cJSON_AddNumberToObject(comp_obj, "font_size", text->font_size);
            cJSON_AddBoolToObject(comp_obj, "wrap", text->wrap);
            cJSON_AddBoolToObject(comp_obj, "raycast_target", text->raycast_target);
        }


        // --- Save UI Button ---
        if (scene->component_masks[i] & COMPONENT_UI_BUTTON)
        {
            UIButtonComponent* button = Entity_GetUIButton((Entity){i, scene});
            cJSON* comp_obj = cJSON_AddObjectToObject(entity_obj, "ui_button");
            cJSON_AddBoolToObject(comp_obj, "active", button->is_active);
            cJSON_AddBoolToObject(comp_obj, "interactable", button->interactable);
            cJSON_AddItemToObject(comp_obj, "color_normal", SaveColor(button->color_normal));
            cJSON_AddItemToObject(comp_obj, "color_hovered", SaveColor(button->color_hovered));
            cJSON_AddItemToObject(comp_obj, "color_pressed", SaveColor(button->color_pressed));
            cJSON_AddItemToObject(comp_obj, "color_disabled", SaveColor(button->color_disabled));
        }


        // --- Save Scripts ---
        if (scene->component_masks[i] & COMPONENT_SCRIPT)
        {
            ScriptComponent* sc = &scene->scripts[i];
            cJSON* scripts_array = cJSON_AddArrayToObject(entity_obj, "scripts");
            
            for (uint32_t s = 0; s < sc->count; s++)
            {
                cJSON* script_json = cJSON_CreateObject();
                
                // Ask bridge function to write its variables into this script_json object
                if (sc->instances[s].OnSerialize)
                    sc->instances[s].OnSerialize((Entity){i, scene}, sc->instances[s].instance_data, script_json);
                
                cJSON_AddItemToArray(scripts_array, script_json);
            }
        }


        cJSON_AddItemToArray(entities_array, entity_obj);
    }

    
    // Convert the JSON DOM to a formatted string
    char* json_string = cJSON_Print(root);
    cJSON_Delete(root);
    if (!json_string)
        return false;

    // Write it to disk
    bool ok = false;
    FILE* file = fopen(filepath, "wb");
    if (file)
    {
        size_t len = strlen(json_string);
        size_t written = fwrite(json_string, 1, len, file);
        fclose(file);
        ok = (written == len);
    }

    // Clean up memory
    free(json_string);
    return ok;
}










// Loads a scene from a specified filepath
bool Scene_Load(Scene* scene, const char* filepath)
{
    if (!scene)
        return false;

    char* buffer = IO_ReadTextFile(filepath);
    
    if (!buffer)
        return false;

    // Parse JSON
    cJSON* root = cJSON_Parse(buffer);
    free(buffer);
    if (!root)
        return false;

    Scene_Clear(scene);
    Scene_RemoveEnvironmentMap(scene);
    scene->main_camera_id = ENTITY_NONE;

    // Assets referenced by the file are resolved through the asset manager
    AssetManager* am = scene->asset_manager;
    if (!am)
        Log_Warning("WARNING: Scene_Load called on a scene without an asset manager. Asset references will not resolve");

    // Auto-load any declared asset manifest (falls back to pre-loaded assets when absent)
    LoadAssetsHeader(am, root);

    cJSON* ambient_r = cJSON_GetObjectItemCaseSensitive(root, "ambient_r");
    cJSON* ambient_g = cJSON_GetObjectItemCaseSensitive(root, "ambient_g");
    cJSON* ambient_b = cJSON_GetObjectItemCaseSensitive(root, "ambient_b");
    cJSON* ambient_a = cJSON_GetObjectItemCaseSensitive(root, "ambient_a");
    cJSON* ambient_int = cJSON_GetObjectItemCaseSensitive(root, "ambient_illumination");

    if (ambient_r && ambient_g && ambient_b)
    {
        scene->ambient_color.r = (float)ambient_r->valuedouble;
        scene->ambient_color.g = (float)ambient_g->valuedouble;
        scene->ambient_color.b = (float)ambient_b->valuedouble;
        scene->ambient_color.a = ambient_a ? (float)ambient_a->valuedouble : 1.0f;
    }

    if (ambient_int)
        scene->ambient_illumination = (float)ambient_int->valuedouble;

    cJSON* exposure_json = cJSON_GetObjectItemCaseSensitive(root, "exposure");
    if (exposure_json && cJSON_IsNumber(exposure_json))
        scene->exposure = (float)exposure_json->valuedouble;

    cJSON* bg_json = cJSON_GetObjectItemCaseSensitive(root, "background_color");
    if (bg_json)
        scene->background_color = LoadColor(bg_json);

    cJSON* main_cam_json = cJSON_GetObjectItemCaseSensitive(root, "main_camera_id");
    if (main_cam_json && cJSON_IsNumber(main_cam_json))
        scene->main_camera_id = (uint32_t)main_cam_json->valueint;

    const char* env_map_name = GetJsonString(root, "env_map_name");
    if (env_map_name && am)
    {
        EnvironmentMap* env_map = Asset_GetEnvironmentMapByName(am, env_map_name);
        if (env_map)
            Scene_SetEnvironmentMap(scene, env_map);
    }

    uint32_t* parent_ids = malloc(sizeof(uint32_t) * MAX_ENTITIES);
    if (!parent_ids)
    {
        cJSON_Delete(root);
        return false;
    }

    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
        parent_ids[i] = ENTITY_NONE;

    cJSON* entities_array = cJSON_GetObjectItemCaseSensitive(root, "entities");
    cJSON* entity_json = NULL;

    cJSON_ArrayForEach(entity_json, entities_array)
    {
        cJSON* id_json = cJSON_GetObjectItemCaseSensitive(entity_json, "id");
        cJSON* mask_json = cJSON_GetObjectItemCaseSensitive(entity_json, "component_mask");
        if (!id_json || !mask_json)
            continue;

        uint32_t id = (uint32_t)id_json->valueint;
        if (id >= MAX_ENTITIES)
            continue;

        uint32_t mask = (uint32_t)mask_json->valueint;
        
        // Make the entity and set its component masks
        Entity e = { id, scene };
        bool active_self = GetJsonBool(entity_json, "active", true);
        scene->is_active_self[id] = active_self;
        scene->is_active_in_hierarchy[id] = active_self;
        scene->component_masks[id] = mask;

        cJSON* layer_mask_json = cJSON_GetObjectItemCaseSensitive(entity_json, "layer_mask");
        scene->layer_masks[id] = layer_mask_json ? (uint32_t)layer_mask_json->valueint : DEFAULT_ENTITY_LAYER_MASK;

        // Load Name & Tag
        const char* name_str = GetJsonString(entity_json, "name");
        if (name_str)
            Entity_SetName(e, name_str);
        else
            scene->names[id].name[0] = '\0';

        const char* tag_str = GetJsonString(entity_json, "tag");
        if (tag_str)
            Entity_SetTag(e, tag_str);
        else
            scene->tags[id].tag[0] = '\0';

        cJSON* parent_json = cJSON_GetObjectItemCaseSensitive(entity_json, "parent_id");
        if (parent_json && cJSON_IsNumber(parent_json))
        {
            uint32_t pid = (uint32_t)parent_json->valueint;
            if (pid < MAX_ENTITIES && pid != id)
                parent_ids[id] = pid;
        }


        // --- Load Transforms ---
        if (mask & COMPONENT_TRANSFORM)
        {
            cJSON* comp_obj = cJSON_GetObjectItemCaseSensitive(entity_json, "transform");
            Entity_AddTransform(e);
            Transform* t = &scene->transforms[id];
            if (comp_obj)
            {
                t->local_position = LoadVec3(cJSON_GetObjectItemCaseSensitive(comp_obj, "position"));
                t->local_rotation = LoadQuat(cJSON_GetObjectItemCaseSensitive(comp_obj, "rotation"));
                t->local_scale    = LoadVec3(cJSON_GetObjectItemCaseSensitive(comp_obj, "scale"));
                t->local_rotation_euler = QuaternionToEuler(t->local_rotation);
            }
            t->is_dirty = true;
        }


        // --- Load Cameras ---
        if (mask & COMPONENT_CAMERA)
        {
            cJSON* comp_obj = cJSON_GetObjectItemCaseSensitive(entity_json, "camera");
            Entity_AddCamera(e);
            CameraComponent* cam = &scene->cameras[id];
            if (comp_obj)
            {
                cam->is_active = GetJsonBool(comp_obj, "active", true);
                cam->fov = (float)GetJsonNumber(comp_obj, "fov", cam->fov);
                cam->nearZ = (float)GetJsonNumber(comp_obj, "nearZ", cam->nearZ);
                cam->farZ = (float)GetJsonNumber(comp_obj, "farZ", cam->farZ);
                cam->culling_masks = (uint32_t)GetJsonNumber(comp_obj, "culling_masks", ALL_LAYERS_MASK);
                cam->render_order = (int)GetJsonNumber(comp_obj, "render_order", 0);
                cam->clear_flags = (CameraClearFlags)(int)GetJsonNumber(comp_obj, "clear_flags", (double)(CLEAR_COLOR | CLEAR_DEPTH));
                cam->viewport_x = (uint32_t)GetJsonNumber(comp_obj, "viewport_x", 0);
                cam->viewport_y = (uint32_t)GetJsonNumber(comp_obj, "viewport_y", 0);
                cam->viewport_width = (uint32_t)GetJsonNumber(comp_obj, "viewport_width", 0);
                cam->viewport_height = (uint32_t)GetJsonNumber(comp_obj, "viewport_height", 0);
            }
        }


        // --- Load Renderables ---
        if (mask & COMPONENT_MESH_RENDERER)
        {
            cJSON* comp_obj = cJSON_GetObjectItemCaseSensitive(entity_json, "mesh_renderer");
            Entity_AddMeshRenderer(e);
            MeshRendererComponent* r = &scene->mesh_renderers[id];
            if (comp_obj)
            {
                r->is_active = GetJsonBool(comp_obj, "active", true);
                r->casts_shadows = GetJsonBool(comp_obj, "casts_shadows", true);
                r->receives_shadows = GetJsonBool(comp_obj, "receives_shadows", true);

                r->mesh = LoadStaticMeshRef(am, comp_obj);
                r->material = LoadMaterialData(am, comp_obj, true);
            }
        }


        // --- Load Skinned Renderables ---
        if (mask & COMPONENT_SKINNED_MESH_RENDERER)
        {
            cJSON* comp_obj = cJSON_GetObjectItemCaseSensitive(entity_json, "skinned_mesh_renderer");
            Entity_AddSkinnedMeshRenderer(e);
            SkinnedMeshRendererComponent* r = &scene->skinned_mesh_renderers[id];
            if (comp_obj)
            {
                r->is_active = GetJsonBool(comp_obj, "active", true);
                r->casts_shadows = GetJsonBool(comp_obj, "casts_shadows", true);
                r->receives_shadows = GetJsonBool(comp_obj, "receives_shadows", true);
                r->root_animator_entity_id = (uint32_t)GetJsonNumber(comp_obj, "root_animator_entity_id", id);

                r->mesh = LoadSkinnedMeshRef(am, comp_obj);
                r->material = LoadMaterialData(am, comp_obj, true);
            }
        }


        // --- Load Point Lights ---
        if (mask & COMPONENT_LIGHT)
        {
            cJSON* comp_obj = cJSON_GetObjectItemCaseSensitive(entity_json, "light");
            Entity_AddLight(e);
            LightComponent* l = &scene->lights[id];
            if (comp_obj)
            {
                l->is_active = GetJsonBool(comp_obj, "active", true);
                l->type = (LightType)(int)GetJsonNumber(comp_obj, "type", l->type);
                cJSON* color = cJSON_GetObjectItemCaseSensitive(comp_obj, "color");
                if (color) l->color = LoadColor(color);
                l->intensity = (float)GetJsonNumber(comp_obj, "intensity", l->intensity);
                l->ambient_strength = (float)GetJsonNumber(comp_obj, "ambient_strength", l->ambient_strength);
                l->constant = (float)GetJsonNumber(comp_obj, "constant", l->constant);
                l->linear = (float)GetJsonNumber(comp_obj, "linear", l->linear);
                l->quadratic = (float)GetJsonNumber(comp_obj, "quadratic", l->quadratic);
                l->inner_cut_off = (float)GetJsonNumber(comp_obj, "inner_cut_off", l->inner_cut_off);
                l->outer_cut_off = (float)GetJsonNumber(comp_obj, "outer_cut_off", l->outer_cut_off);
                l->shadow_box_size = (float)GetJsonNumber(comp_obj, "shadow_box_size", (l->type == LIGHT_DIRECTIONAL) ? 20.0 : 0.0);
                l->shadow_cascade_count = (uint8_t)GetJsonNumber(comp_obj, "shadow_cascade_count", SHADOW_CASCADE_COUNT_DEFAULT);
                l->shadow_max_distance = (float)GetJsonNumber(comp_obj, "shadow_max_distance", 100.0);
                l->cascade_split_lambda = (float)GetJsonNumber(comp_obj, "cascade_split_lambda", 0.5);
                l->cascade_blend_fraction = (float)GetJsonNumber(comp_obj, "cascade_blend_fraction", 0.12);
                l->casts_shadows = GetJsonBool(comp_obj, "casts_shadows", true);
            }
        }


        // --- Load Colliders ---
        // Call the physics creation functions to rebuild pointers
        if (mask & COMPONENT_COLLIDER)
        {
            cJSON* comp_obj = cJSON_GetObjectItemCaseSensitive(entity_json, "collider");
            if (comp_obj)
            {
                int type = (int)GetJsonNumber(comp_obj, "type", COLLIDER_BOX);
                bool is_trigger = GetJsonBool(comp_obj, "is_trigger", false);
                bool is_convex = GetJsonBool(comp_obj, "is_convex", false);
            
                CollisionLayer layer = (CollisionLayer)(uint32_t)GetJsonNumber(comp_obj, "layer", COLLISION_LAYER_DEFAULT);
                CollisionMask col_mask = (CollisionMask)(uint32_t)GetJsonNumber(comp_obj, "mask", COLLISION_MASK_ALL);

                if (type == COLLIDER_BOX)
                {
                    Vector3 extents = LoadVec3(cJSON_GetObjectItemCaseSensitive(comp_obj, "extents"));
                    Entity_AddColliderBox(e);
                    ColliderComponent* c = Entity_GetCollider(e);
                    c->is_trigger = is_trigger;
                    c->extents = extents;
                    if (c->physics_handle)
                    {
                        Physics_SetBoxExtents(c->physics_handle, extents);
                        Physics_SetBodySimulationState(scene->physics_world, c->physics_handle, !is_trigger);
                    }
                }
                else if (type == COLLIDER_SPHERE)
                {
                    float radius = (float)GetJsonNumber(comp_obj, "radius", 0.5);
                    Entity_AddColliderSphere(e);
                    ColliderComponent* c = Entity_GetCollider(e);
                    c->is_trigger = is_trigger;
                    c->radius = radius;
                    if (c->physics_handle)
                    {
                        Physics_SetSphereRadius(c->physics_handle, radius);
                    }
                }
                else if (type == COLLIDER_MESH)
                {
                    Mesh* mesh_ptr = LoadStaticMeshRef(am, comp_obj);
                    if (mesh_ptr)
                    {
                        Entity_AddColliderMesh(e);
                        ColliderComponent* c = Entity_GetCollider(e);
                        c->is_trigger = is_trigger;
                        c->is_convex = is_convex;
                        c->mesh_ptr = mesh_ptr;

                        cJSON* mesh_scale_json = cJSON_GetObjectItemCaseSensitive(comp_obj, "mesh_scale");
                        if (mesh_scale_json)
                            c->mesh_scale = LoadVec3(mesh_scale_json);

                        Transform* t = &e.scene->transforms[e.id];
                        if (is_convex)
                        {
                            c->physics_handle = Physics_CreateConvexCollider(
                                e.scene->physics_world, e.id, t->local_position,
                                mesh_ptr->vertices, sizeof(Vertex3D), mesh_ptr->vertex_count, is_trigger
                            );
                        }
                        else
                        {
                            c->physics_handle = Physics_CreateMeshCollider(
                                e.scene->physics_world, e.id, t->local_position,
                                mesh_ptr->vertices, sizeof(Vertex3D), mesh_ptr->vertex_count,
                                mesh_ptr->indices, mesh_ptr->index_count, is_trigger
                            );
                        }

                        Physics_SetBodyScale(c->physics_handle, t->local_scale);
                        Physics_SetBodyRotation(c->physics_handle, t->local_rotation);
                    }
                }

                // Reapply layers
                Collider_SetLayerAndMask(e, layer, col_mask);
            }
        }


        // --- Load Rigidbodies ---
        // Must be done after loading colliders so it has a shape to attach to
        if (mask & COMPONENT_RIGIDBODY)
        {
            cJSON* comp_obj = cJSON_GetObjectItemCaseSensitive(entity_json, "rigidbody");
            if (comp_obj)
            {
                float mass = (float)GetJsonNumber(comp_obj, "mass", 1.0);
                Entity_AddRigidbody(e);
                RigidbodyComponent* rb = Entity_GetRigidbody(e);

                if (rb)
                {
                    rb->mass = mass;
                    ColliderComponent* c = Entity_GetCollider(e);
                    if (c && c->physics_handle)
                        Physics_RecalculateMass(c->physics_handle, mass);

                    rb->is_kinematic = GetJsonBool(comp_obj, "is_kinematic", false);
                    Rigidbody_SetKinematic(e, rb->is_kinematic);
                    
                    rb->use_gravity = GetJsonBool(comp_obj, "use_gravity", true);
                    Rigidbody_SetGravity(e, rb->use_gravity);
                    
                    rb->linear_drag = (float)GetJsonNumber(comp_obj, "linear_drag", 0.0);
                    rb->angular_drag = (float)GetJsonNumber(comp_obj, "angular_drag", 0.05);
                    
                    rb->freeze_rot_x = GetJsonBool(comp_obj, "freeze_rot_x", false);
                    rb->freeze_rot_y = GetJsonBool(comp_obj, "freeze_rot_y", false);
                    rb->freeze_rot_z = GetJsonBool(comp_obj, "freeze_rot_z", false);
                    
                    if ((mask & COMPONENT_COLLIDER) && c && c->physics_handle)
                        Physics_SetRotationConstraints(c->physics_handle, rb->freeze_rot_x, rb->freeze_rot_y, rb->freeze_rot_z);
                }
            }
        }


        // --- Load Audio Listener ---
        if (mask & COMPONENT_AUDIO_LISTENER)
        {
            cJSON* comp_obj = cJSON_GetObjectItemCaseSensitive(entity_json, "audio_listener");
            Entity_AddAudioListener(e);
            AudioListenerComponent* al = &scene->audio_listeners[id];
            al->is_active = GetJsonBool(comp_obj, "active", true);
        }


        // --- Load Audio Source ---
        if (mask & COMPONENT_AUDIO_SOURCE)
        {
            cJSON* comp_obj = cJSON_GetObjectItemCaseSensitive(entity_json, "audio_source");
            Entity_AddAudioSource(e);
            AudioSourceComponent* as = &scene->audio_sources[id];
            if (comp_obj)
            {
                as->is_active = GetJsonBool(comp_obj, "active", true);
                as->volume = (float)GetJsonNumber(comp_obj, "volume", as->volume);
                as->pitch = (float)GetJsonNumber(comp_obj, "pitch", as->pitch);
                as->loop = GetJsonBool(comp_obj, "loop", as->loop);
                as->play_on_awake = GetJsonBool(comp_obj, "play_on_awake", as->play_on_awake);
                as->is_spatial = GetJsonBool(comp_obj, "is_spatial", as->is_spatial);
                as->min_distance = (float)GetJsonNumber(comp_obj, "min_distance", as->min_distance);
                as->max_distance = (float)GetJsonNumber(comp_obj, "max_distance", as->max_distance);
                const char* clip_name = GetJsonString(comp_obj, "clip_name");
                if (clip_name && am)
                    as->clip = Asset_GetAudioClipByName(am, clip_name);
            }
        }


        // --- Load Animator ---
        if (mask & COMPONENT_ANIMATOR)
        {
            cJSON* comp_obj = cJSON_GetObjectItemCaseSensitive(entity_json, "animator");
            Entity_AddAnimator(e);
            AnimatorComponent* anim = Entity_GetAnimator(e);
            if (comp_obj && anim)
            {
                const char* model_name = GetJsonString(comp_obj, "model_name");
                Model* skel_model = (model_name && am) ? Asset_GetModelByName(am, model_name) : NULL;
                if (skel_model && skel_model->skeleton)
                    Animator_SetSkeleton(e, skel_model->skeleton);

                const char* clip_model_name = GetJsonString(comp_obj, "clip_model_name");
                Model* clip_model = (clip_model_name && am) ? Asset_GetModelByName(am, clip_model_name) : skel_model;
                
                if (clip_model)
                {
                    AnimationClip* resolved_clip = NULL;
                    const char* clip_name = GetJsonString(comp_obj, "clip_name");

                    if (clip_name)
                        resolved_clip = Asset_GetModelAnimationByName(clip_model, clip_name);
                    
                    if (!resolved_clip)
                    {
                        cJSON* idx_json = cJSON_GetObjectItemCaseSensitive(comp_obj, "clip_index");
                        if (idx_json && cJSON_IsNumber(idx_json))
                        {
                            uint32_t idx = (uint32_t)idx_json->valueint;
                            if (idx < clip_model->animation_count)
                                resolved_clip = clip_model->animations[idx];
                        }
                    }

                    if (resolved_clip)
                        Animator_SetClip(e, resolved_clip);
                }

                anim->is_active = GetJsonBool(comp_obj, "active", true);
                anim->is_playing = GetJsonBool(comp_obj, "is_playing", true);
                anim->playback_speed = (float)GetJsonNumber(comp_obj, "playback_speed", 1.0);
                anim->current_time_ticks = (float)GetJsonNumber(comp_obj, "current_time_ticks", 0.0);
            }
        }


        // --- Load Bone Attachment ---
        if (mask & COMPONENT_BONE_ATTACHMENT)
        {
            cJSON* comp_obj = cJSON_GetObjectItemCaseSensitive(entity_json, "bone_attachment");
            Entity_AddBoneAttachment(e);
            BoneAttachmentComponent* ba = Entity_GetBoneAttachment(e);

            if (comp_obj && ba)
            {
                ba->is_active = GetJsonBool(comp_obj, "active", true);
                ba->target_bone_index = (int)GetJsonNumber(comp_obj, "target_bone_index", 0);
                cJSON* offset_json = cJSON_GetObjectItemCaseSensitive(comp_obj, "local_offset");
                if (offset_json)
                    ba->local_offset = LoadMat4(offset_json);
            }
        }


        // --- Load Line Renderer ---
        if (mask & COMPONENT_LINE_RENDERER)
        {
            cJSON* comp_obj = cJSON_GetObjectItemCaseSensitive(entity_json, "line_renderer");
            Entity_AddLineRenderer(e);
            LineRendererComponent* line = &scene->line_renderers[id];

            if (comp_obj)
            {
                line->is_active = GetJsonBool(comp_obj, "active", true);
                line->start_thickness = (float)GetJsonNumber(comp_obj, "start_thickness", line->start_thickness);
                line->end_thickness = (float)GetJsonNumber(comp_obj, "end_thickness", line->end_thickness);
                cJSON* color = cJSON_GetObjectItemCaseSensitive(comp_obj, "color");
                if (color) line->color = LoadColor(color);
                line->is_loop = GetJsonBool(comp_obj, "is_loop", false);
                line->use_world_space = GetJsonBool(comp_obj, "use_world_space", true);
                cJSON* pts_arr = cJSON_GetObjectItemCaseSensitive(comp_obj, "points");

                if (pts_arr && cJSON_IsArray(pts_arr))
                {
                    int arr_count = cJSON_GetArraySize(pts_arr);
                    if (arr_count > MAX_LINE_POINTS)
                        arr_count = MAX_LINE_POINTS;
                    for (int p = 0; p < arr_count; p++)
                        LineRenderer_AddPoint(line, LoadVec3(cJSON_GetArrayItem(pts_arr, p)));
                }

                line->material = LoadMaterialData(am, comp_obj, false);
            }
        }


        // --- Load Sprite Renderer ---
        if (mask & COMPONENT_SPRITE_RENDERER)
        {
            cJSON* comp_obj = cJSON_GetObjectItemCaseSensitive(entity_json, "sprite_renderer");
            Entity_AddSpriteRenderer(e);
            SpriteRendererComponent* sprite = &scene->sprite_renderers[id];

            if (comp_obj)
            {
                sprite->is_active = GetJsonBool(comp_obj, "active", true);
                cJSON* color = cJSON_GetObjectItemCaseSensitive(comp_obj, "color");
                if (color) sprite->color = LoadColor(color);
                sprite->material = LoadMaterialData(am, comp_obj, false);
            }
        }


        // --- Loads a Text Renderer ---
        if (mask & COMPONENT_TEXT_RENDERER)
        {
            cJSON* comp_obj = cJSON_GetObjectItemCaseSensitive(entity_json, "text_renderer");
            Entity_AddTextRenderer(e);
            TextRendererComponent* text = Entity_GetTextRenderer(e);

            if (comp_obj && text)
            {
                text->is_active = GetJsonBool(comp_obj, "active", true);
                const char* text_str = GetJsonString(comp_obj, "text");

                if (text_str)
                    TextScope_SetText(&text->scope, text_str);
                
                const char* font_name = GetJsonString(comp_obj, "font_name");
                if (font_name && am)
                    text->scope.font = Asset_GetFontByName(am, font_name);
                
                cJSON* color = cJSON_GetObjectItemCaseSensitive(comp_obj, "color");
                if (color) text->scope.color = LoadColor(color);
                text->scope.font_size = (float)GetJsonNumber(comp_obj, "font_size", text->scope.font_size);
                text->size_scale = (float)GetJsonNumber(comp_obj, "size_scale", text->size_scale);
                text->horizontal_align = (TextHorizontalAlign)(int)GetJsonNumber(comp_obj, "horizontal_align", text->horizontal_align);
                text->vertical_align = (TextVerticalAlign)(int)GetJsonNumber(comp_obj, "vertical_align", text->vertical_align);
                text->is_lit = GetJsonBool(comp_obj, "lit", text->is_lit);
            }
        }


        // --- Load Local IBL Probes ---
        if (mask & COMPONENT_REFLECTION_PROBE)
        {
            cJSON* comp_obj = cJSON_GetObjectItemCaseSensitive(entity_json, "reflection_probe");
            if (comp_obj)
            {
                Vector3 extents = LoadVec3(cJSON_GetObjectItemCaseSensitive(comp_obj, "box_extents"));
                cJSON* blend = cJSON_GetObjectItemCaseSensitive(comp_obj, "blend_distance");
                cJSON* resolution = cJSON_GetObjectItemCaseSensitive(comp_obj, "capture_resolution");
                Entity_AddReflectionProbe(e);
                ReflectionProbeComponent* probe = Entity_GetReflectionProbe(e);
                probe->box_extents = extents;
                probe->blend_distance = blend ? (float)blend->valuedouble : 1.0f;
                probe->capture_resolution = resolution ? (uint32_t)resolution->valueint : 128;
                probe->is_active = GetJsonBool(comp_obj, "active", true);
                probe->priority = (int32_t)GetJsonNumber(comp_obj, "priority", 0);
                probe->dirty = true;
                probe->captured = false;
            }
        }


        // --- Loads a rect transform ---
        if (mask & COMPONENT_UI_RECT_TRANSFORM)
        {
            cJSON* comp_obj = cJSON_GetObjectItemCaseSensitive(entity_json, "rect_transform");
            Entity_AddRectTransform(e);
            RectTransformComponent* rect = Entity_GetRectTransform(e);
            if (comp_obj && rect)
            {
                rect->anchor_min = LoadVec2(cJSON_GetObjectItemCaseSensitive(comp_obj, "anchor_min"));
                rect->anchor_max = LoadVec2(cJSON_GetObjectItemCaseSensitive(comp_obj, "anchor_max"));
                rect->pivot = LoadVec2(cJSON_GetObjectItemCaseSensitive(comp_obj, "pivot"));
                rect->size_delta = LoadVec2(cJSON_GetObjectItemCaseSensitive(comp_obj, "size_delta"));
                rect->anchored_position = LoadVec2(cJSON_GetObjectItemCaseSensitive(comp_obj, "anchored_position"));
                rect->is_dirty = true;
                RectTransform_MarkDirty(e);
            }
        }


        // --- Loads a UI Canvas ---
        if (mask & COMPONENT_UI_CANVAS)
        {
            cJSON* comp_obj = cJSON_GetObjectItemCaseSensitive(entity_json, "ui_canvas");
            Entity_AddUICanvas(e);
            UICanvasComponent* canvas = Entity_GetUICanvas(e);
            if (comp_obj && canvas)
            {
                canvas->is_active = GetJsonBool(comp_obj, "active", true);
                canvas->sort_order = (int)GetJsonNumber(comp_obj, "sort_order", canvas->sort_order);
                canvas->scale_mode = (UICanvasScaleMode)(int)GetJsonNumber(comp_obj, "scale_mode", canvas->scale_mode);
                cJSON* reference = cJSON_GetObjectItemCaseSensitive(comp_obj, "reference_resolution");
                if (reference) canvas->reference_resolution = LoadVec2(reference);
                canvas->match_width_or_height = (float)GetJsonNumber(comp_obj, "match_width_or_height", canvas->match_width_or_height);
                canvas->blocks_raycasts = GetJsonBool(comp_obj, "blocks_raycasts", canvas->blocks_raycasts);
            }
        }


        // --- Loads a UI Image ---
        if (mask & COMPONENT_UI_IMAGE)
        {
            cJSON* comp_obj = cJSON_GetObjectItemCaseSensitive(entity_json, "ui_image");
            Texture* tex = LoadTextureRef(am, comp_obj, "texture_name", "texture_builtin");

            Entity_AddUIImage(e);
            UIImageComponent* image = Entity_GetUIImage(e);
            image->texture = tex;
            if (comp_obj && image)
            {
                image->is_active = GetJsonBool(comp_obj, "active", true);
                cJSON* color = cJSON_GetObjectItemCaseSensitive(comp_obj, "color");
                if (color) image->color = LoadColor(color);
                image->raycast_target = GetJsonBool(comp_obj, "raycast_target", image->raycast_target);
            }
        }


        // --- Loads a UI Text ---
        if (mask & COMPONENT_UI_TEXT)
        {
            cJSON* comp_obj = cJSON_GetObjectItemCaseSensitive(entity_json, "ui_text");
            const char* text_value = GetJsonString(comp_obj, "text");
            const char* font_name = GetJsonString(comp_obj, "font_name");
            Font* font = (font_name && am) ? Asset_GetFontByName(am, font_name) : NULL;

            Entity_AddUIText(e);
            UITextComponent* text = Entity_GetUIText(e);
            if (text_value) snprintf(text->text, 255, "%s", text_value);
            else text->text[0] = '\0';
            text->text[255] = '\0';
            text->font = font;
            text->font_size = font ? font->size : 32.0f;
            
            if (comp_obj && text)
            {
                text->is_active = GetJsonBool(comp_obj, "active", true);
                cJSON* color = cJSON_GetObjectItemCaseSensitive(comp_obj, "color");
                if (color) text->color = LoadColor(color);
                text->alignment = (UITextAlignment)(int)GetJsonNumber(comp_obj, "alignment", text->alignment);
                text->font_size = (float)GetJsonNumber(comp_obj, "font_size", text->font_size);
                text->wrap = GetJsonBool(comp_obj, "wrap", text->wrap);
                text->raycast_target = GetJsonBool(comp_obj, "raycast_target", text->raycast_target);
            }
        }


        // --- Loads a UI Button ---
        if (mask & COMPONENT_UI_BUTTON)
        {
            cJSON* comp_obj = cJSON_GetObjectItemCaseSensitive(entity_json, "ui_button");
            Entity_AddUIButton(e);
            UIButtonComponent* button = Entity_GetUIButton(e);
            if (comp_obj && button)
            {
                button->is_active = GetJsonBool(comp_obj, "active", true);
                button->interactable = GetJsonBool(comp_obj, "interactable", button->interactable);

                cJSON* c_normal = cJSON_GetObjectItemCaseSensitive(comp_obj, "color_normal");
                if (c_normal) button->color_normal = LoadColor(c_normal);
                cJSON* c_hovered = cJSON_GetObjectItemCaseSensitive(comp_obj, "color_hovered");
                if (c_hovered) button->color_hovered = LoadColor(c_hovered);
                cJSON* c_pressed = cJSON_GetObjectItemCaseSensitive(comp_obj, "color_pressed");
                if (c_pressed) button->color_pressed = LoadColor(c_pressed);
                cJSON* c_disabled = cJSON_GetObjectItemCaseSensitive(comp_obj, "color_disabled");
                if (c_disabled) button->color_disabled = LoadColor(c_disabled);
            }
        }


        // --- Load Scripts ---
        if (mask & COMPONENT_SCRIPT)
        {
            cJSON* scripts_array = cJSON_GetObjectItemCaseSensitive(entity_json, "scripts");
            cJSON* script_json = NULL;
            cJSON_ArrayForEach(script_json, scripts_array)
            {
                cJSON* class_node = cJSON_GetObjectItemCaseSensitive(script_json, "class_name");
                if (class_node && cJSON_IsString(class_node))
                {
                    // Tell Bridge function to build this class and load the variables
                    Bridge_SpawnScript(e, class_node->valuestring, script_json);
                }
            }
        }
    }


    // Second pass: rebuild parent/child hierarchy now that all entities exist
    for (uint32_t i = 0; i < MAX_ENTITIES; i++)
    {
        uint32_t pid = parent_ids[i];
        if (pid != ENTITY_NONE && (scene->component_masks[i] & COMPONENT_TRANSFORM) && (scene->component_masks[pid] & COMPONENT_TRANSFORM))
        {
            Entity_SetParent((Entity){i, scene}, (Entity){pid, scene});
        }
    }

    free(parent_ids);
    cJSON_Delete(root);
    Scene_UpdateTransforms(scene);
    
    return true;
}