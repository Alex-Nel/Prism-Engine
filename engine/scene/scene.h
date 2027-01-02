#ifndef SCENE_H
#define SCENE_H

#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "core/math_core.h"
#include "core/time_core.h"
#include "core/log_core.h"
#include "core/frustum_core.h"

#include "audio/audio.h"
#include "assets/asset_manager.h"

#include "physics_bridge.h"
#include "scene_structures.h"





// --- Scene API ---

/// Allocates and initializes a new scene with default physics (gravity `(0, -9.81, 0)`) and ambient lighting.
/// @return Owned scene freed by `Scene_Destroy`, or NULL on allocation failure.
Scene* Scene_Create();
/// Shuts down physics and retained UI, then frees `scene` (safe with NULL).
void Scene_Destroy(Scene* scene);
void Scene_Init(Scene* scene);
/// Destroys physics bodies, text GPU resources, and started scripts, clears entity slots, and resets retained UI.
void Scene_Clear(Scene* scene);
/// Saves active non-`"EditorOnly"` entities and scene settings to a JSON file.
bool Scene_Save(Scene* scene, const char* filepath);
/// Clears `scene` and loads entities, settings, and optional asset manifest from a JSON file.
bool Scene_Load(Scene* scene, const char* filepath);

/// Runs scripts, animators, skinned bounds, transforms, bone attachments, line renderers, text renderers, and audio in order.
void Scene_Update(Scene* scene);
/// Runs fixed-update scripts, updates transforms, steps physics/collisions, and syncs transforms back.
void Scene_FixedUpdate(Scene* scene);
void Scene_UpdateScripts(Scene* scene);
void Scene_FixedUpdateScripts(Scene* scene);
/// Syncs the first active audio listener and all active audio sources with the audio backend.
void Scene_UpdateAudio(Scene* scene);
/// Rebuilds billboarded ribbon meshes for active line renderers (`view_position == NULL` uses `main_camera_id`).
void Scene_UpdateLineRenderers(Scene* scene, const Vector3* view_position);
/// Syncs text renderer materials and rebuilds glyph meshes only when the layout hash changes.
void Scene_UpdateTextRenderers(Scene* scene);
/// Advances playing animators by `Time_DeltaTime() * playback_speed` (looping modulo duration) and computes bone palettes.
void Scene_UpdateAnimators(Scene* scene);
void Scene_UpdateSkinnedMeshBounds(Scene* scene);
void Scene_UpdateBoneAttachments(Scene* scene);
/// Rebuilds world matrices and cascades `is_active_in_hierarchy` (firing `OnEnable`/`OnDisable` on changes).
void Scene_UpdateTransforms(Scene* scene);

/// Pushes static, kinematic, and dirty dynamic transforms into the physics world (zeroes velocity on dirty dynamics).
void Scene_SyncPhysicsPreSim(Scene* scene);
/// Steps physics by `Time_FixedDeltaTime()` and dispatches Enter, Exit, and Stay collision/trigger script callbacks.
void Scene_StepPhysicsAndCollisions(Scene* scene);
/// Pulls dynamic (non-kinematic) body transforms back from physics into entity transforms.
void Scene_SyncPhysicsPostSim(Scene* scene);

/// Linear search for the first entity with matching name; returns `{ENTITY_NONE, NULL}` if not found.
Entity Scene_GetEntity(Scene* scene, const char* name);
uint32_t Scene_GetTotalEntityCount(Scene* scene);
uint32_t Scene_GetActiveEntityCount(Scene* scene);
uint32_t Scene_GetAllEntities(Scene* scene, Entity* out_array, uint32_t max_results);
/// Writes up to `max_results` active entities matching `target_tag` into `out_array`.
uint32_t Scene_GetEntitiesWithTag(Scene* scene, const char* target_tag, Entity* out_array, uint32_t max_results);

void Scene_SetAssetManager(Scene* scene, AssetManager* am);
void Scene_SetMainCamera(Scene* scene, Entity camera_entity);
void Scene_SetGravity(Scene* scene, Vector3 gravity);
Vector3 Scene_GetGravity(Scene* scene);
/// Destroys all physics bodies before shutting down the physics world.
void Scene_ShutdownPhysics(Scene* scene);
/// Destroys all entities queued by `Entity_Destroy` (runs `OnDestroy` only if `has_started`).
void Scene_ProcessDestroyQueue(Scene* scene);
/// Sets the scene environment map (NULL disables it) and marks all reflection probes dirty.
void Scene_SetEnvironmentMap(Scene* scene, EnvironmentMap* env_map);
/// Clears the scene environment map and marks all reflection probes dirty.
void Scene_RemoveEnvironmentMap(Scene* scene);
void Scene_SetExposure(Scene* scene, float exposure);
float Scene_GetExposure(Scene* scene);
/// Casts a world-space ray (expects normalized `ray.direction`); delegates to `Physics_Raycast`.
bool Scene_Raycast(Scene* scene, Ray ray, float max_distance, RaycastHit* out_hit, CollisionMask collision_mask, bool hit_triggers);
/// Casts a world-space ray and returns hits sorted nearest-first (expects normalized `ray.direction`).
int Scene_RaycastAll(Scene* scene, Ray ray, float max_distance, RaycastHit* out_hits, int max_hits, CollisionMask collision_mask, bool hit_triggers);



// --- Retained UI API ---

void RetainedUI_Reset(Scene* scene);
void RetainedUI_Shutdown(Scene* scene);
/// Updates layout, processes pointer events, and consumes left-click input when the UI blocks the pointer.
void RetainedUI_PreUpdate(Scene* scene, uint32_t window_w, uint32_t window_h, float mouse_x, float mouse_y, bool mouse_captured);

uint32_t RetainedUI_GatherCanvases(Scene* scene);
void RetainedUI_UpdateLayout(Scene* scene, uint32_t window_w, uint32_t window_h);
void RetainedUI_ProcessPointer(Scene* scene, float mouse_x, float mouse_y, bool mouse_captured);
void RetainedUI_BuildOverlay(Scene* scene);










// --- Entity Lifecycle API ---

/// Allocates an entity with a default `Transform`; returns `{ENTITY_NONE, NULL}` if full or `scene` is NULL.
/// NULL or empty `name` defaults to `"New Entity"`.
Entity Entity_Create(Scene* scene, const char* name);
/// Deactivates `entity` and its descendants and queues them for deletion on the next `Scene_ProcessDestroyQueue`.
void Entity_Destroy(Entity entity);
/// Returns whether `entity` has a non-NULL scene and an in-bounds ID (does not check `component_masks`).
bool Entity_IsValid(Entity entity);
/// Reparents `child` under `parent` (guards against ancestor/descendant cycles; does not preserve world transform).
void Entity_SetParent(Entity child, Entity parent);
Entity Entity_GetParent(Entity entity);
/// Detaches `child` from its parent while preserving its global position, rotation, and scale.
void Entity_RemoveParent(Entity child);
void Entity_SetActive(Entity entity, bool active);
/// Attaches a single-node model to `parent`, or spawns child entities for multi-node models (with bone attachments if animated).
void Entity_AddModel(Entity parent, Model* model);
/// Writes up to `max_count` direct child (or recursive descendant) entity IDs into `out_array`.
uint32_t Entity_GetChildren(Entity entity, uint32_t* out_array, uint32_t max_count, bool recursive);
/// Walks upward to find the first ancestor containing all bits in `component_mask`.
Entity Entity_GetParentWithComponent(Entity entity, uint32_t component_mask);
/// Recursively searches `entity` and its descendants by exact name; returns `{ENTITY_NONE, NULL}` if not found.
Entity Entity_FindChildByName(Entity entity, const char* name);
int Entity_GetAnimatorBoneIndex(Entity entity, const char* bone_name);
/// Destroys the entity's physics body and strips both `COMPONENT_COLLIDER` and `COMPONENT_RIGIDBODY`.
void Entity_RemovePhysics(Entity entity);
/// Converts the physics body back to static (mass 0) and strips only `COMPONENT_RIGIDBODY`.
void Entity_RemoveRigidbody(Entity entity);



// --- Entity Layer and mask functions ---
// Layer indices are in [0, 31]; out-of-range indices are ignored.

void Entity_SetLayer(Entity entity, uint8_t layer_index);
uint8_t Entity_GetLayer(Entity entity);
void Entity_SetLayerMask(Entity entity, uint32_t mask);
uint32_t Entity_GetLayerMask(Entity entity);
void Entity_AddLayer(Entity entity, uint8_t layer_index);
void Entity_RemoveLayer(Entity entity, uint8_t layer_index);
bool Entity_HasLayer(Entity entity, uint8_t layer_index);
void Entity_SetLayerRecursively(Entity entity, uint8_t layer_index);
void Entity_SetLayerMaskRecursively(Entity entity, uint32_t mask);



// --- Removing components ---

/// Removes component bits and runs cleanup (destroys physics/text/animator allocations; removing `RectTransform` strips dependent UI components).
void Entity_RemoveComponent(Entity entity, ComponentMask component);
/// Calls `OnDestroy` if provided (otherwise `free(target_instance_data)`) and removes the matching script slot.
void Entity_UnbindScript(Entity entity, void* target_instance_data);



// --- Component Setters ---
// UI components (Canvas, Image, Text, Button) automatically add a RectTransform if missing.

void Entity_SetName(Entity entity, const char* name);
void Entity_SetTag(Entity entity, const char* name);
void Entity_AddTransform(Entity entity);
void Entity_AddMeshRenderer(Entity entity);
void Entity_AddSkinnedMeshRenderer(Entity entity);
void Entity_AddCamera(Entity entity);
void Entity_AddLight(Entity entity);
void Entity_AddColliderBox(Entity entity);
/// Adds a box collider sized to the entity's `MeshRenderer` local AABB (full width/height/depth).
void Entity_AddColliderBoxAuto(Entity entity);
void Entity_AddColliderSphere(Entity entity);
void Entity_AddColliderMesh(Entity entity);
/// Converts an existing collider into a dynamic rigidbody (`mass = 1.0f`).
/// Ignored if the entity lacks a collider or has a non-convex mesh collider.
void Entity_AddRigidbody(Entity entity);
void Entity_AddAudioListener(Entity entity);
void Entity_AddAudioSource(Entity entity);
void Entity_AddAnimator(Entity entity);
void Entity_AddBoneAttachment(Entity entity);
void Entity_AddLineRenderer(Entity entity);
void Entity_AddSpriteRenderer(Entity entity);
void Entity_AddTextRenderer(Entity entity);
void Entity_AddReflectionProbe(Entity entity);
void Entity_AddUICanvas(Entity entity);
void Entity_AddRectTransform(Entity entity);
void Entity_AddUIImage(Entity entity);
void Entity_AddUIText(Entity entity);
void Entity_AddUIButton(Entity entity);
void Entity_BindScript(Entity entity, ScriptInstance new_script);
void Script_SetActive(Entity entity, void* instance_data, bool active);
/// External bridge (implemented in `ScriptRegistry.cpp`) called by `Scene_Load` to instantiate serialized scripts.
void Bridge_SpawnScript(Entity raw_e, const char* class_name, struct cJSON* json_data);
bool Script_IsActive(Entity entity, void* instance_data);



// --- Component Getters ---

const char* Entity_GetName(Entity entity);
const char* Entity_GetTag(Entity entity);
Transform* Entity_GetTransform(Entity entity);
MeshRendererComponent* Entity_GetMeshRenderer(Entity entity);
SkinnedMeshRendererComponent* Entity_GetSkinnedMeshRenderer(Entity entity);
Mesh* Entity_GetMesh(Entity entity);
SkinnedMesh* Entity_GetSkinnedMesh(Entity entity);
CameraComponent* Entity_GetCamera(Entity entity);
LightComponent* Entity_GetLight(Entity entity);
ColliderComponent* Entity_GetCollider(Entity entity);
RigidbodyComponent* Entity_GetRigidbody(Entity entity);
AudioListenerComponent* Entity_GetAudioListener(Entity entity);
AudioSourceComponent* Entity_GetAudioSource(Entity entity);
AnimatorComponent* Entity_GetAnimator(Entity entity);
BoneAttachmentComponent* Entity_GetBoneAttachment(Entity entity);
LineRendererComponent* Entity_GetLineRenderer(Entity entity);
SpriteRendererComponent* Entity_GetSpriteRenderer(Entity entity);
TextRendererComponent* Entity_GetTextRenderer(Entity entity);
ReflectionProbeComponent* Entity_GetReflectionProbe(Entity entity);
UICanvasComponent* Entity_GetUICanvas(Entity entity);
RectTransformComponent* Entity_GetRectTransform(Entity entity);
UIImageComponent* Entity_GetUIImage(Entity entity);
UITextComponent* Entity_GetUIText(Entity entity);
UIButtonComponent* Entity_GetUIButton(Entity entity);
ScriptComponent* Entity_GetScripts(Entity entity);










// --- Transform Setters and Getters ---
// Euler angles are in radians. Global setters derive local values from `parent_t` (NULL = root).

void Transform_SetLocalPosition(Transform* t, Vector3 position);
void Transform_SetLocalRotation(Transform* t, Quaternion rotation);
void Transform_SetLocalRotationEuler(Transform* t, Vector3 euler_angles);
void Transform_SetLocalScale(Transform* t, Vector3 scale);

void Transform_SetGlobalPosition(Transform* t, Transform* parent_t, Vector3 global_position);
void Transform_SetGlobalRotation(Transform* t, Transform* parent_t, Quaternion global_rotation);
void Transform_SetGlobalRotationEuler(Transform* t, Transform* parent_t, Vector3 global_euler);
void Transform_SetGlobalScale(Transform* t, Transform* parent_t, Vector3 global_scale);

Vector3 Transform_GetLocalPosition(Transform* t);
Vector3 Transform_GetGlobalPosition(Transform* t);
Quaternion Transform_GetGlobalRotation(Transform* t);
Vector3 Transform_GetGlobalScale(Transform* t);

/// Normalized world-space `-Z` axis of `t` (defaults to `(0, 0, -1)` if NULL or degenerate).
Vector3 Transform_GetForwardVector(Transform* t);
Vector3 Transform_GetRightVector(Transform* t);
Vector3 Transform_GetUpVector(Transform* t);

void Transform_Translate(Transform* t, Vector3 translation);
void Transform_RotateEuler(Transform* t, Vector3 euler_addition);



// --- Rigidbody setters and functions ---

void Rigidbody_SetGravity(Entity entity, bool use_gravity);
void Rigidbody_SetKinematic(Entity entity, bool is_kinematic);
void Rigidbody_SetLinearVelocity(Entity entity, Vector3 velocity);
/// Moves kinematic bodies directly; pushes dynamic bodies via velocity to reach `position` in one fixed step.
void Rigidbody_MovePosition(Entity entity, Vector3 position);
void Rigidbody_AddForce(Entity entity, Vector3 force, ForceMode mode);
void Rigidbody_AddForceAtPosition(Entity entity, Vector3 force, Vector3 world_point, ForceMode mode);
void Rigidbody_SetMass(Entity entity, float mass);
void Rigidbody_SetDamping(Entity entity, float linear_drag, float angular_drag);
void Rigidbody_SetRotationConstraints(Entity entity, bool freeze_x, bool freeze_y, bool freeze_z);



// --- Collider setters ---

void Collider_SetLayerAndMask(Entity entity, CollisionLayer layer, CollisionMask mask);
/// Updates full box size `(width, height, depth)` and recalculates mass for dynamic rigidbodies.
void Collider_SetBoxExtents(Entity entity, Vector3 new_extents);
void Collider_SetSphereRadius(Entity entity, float new_radius);
void Collider_SetMeshScale(Entity entity, Vector3 scale);
/// Rebuilds a mesh collider as convex or static triangle mesh (forces rigidbody mass to 0 when non-convex).
void Collider_SetConvex(Entity entity, bool is_convex);
/// Rebuilds a mesh collider with `mesh` (forces rigidbody mass to 0 when non-convex; NULL destroys physics body).
void Collider_SetMesh(Entity entity, Mesh* mesh, bool is_convex);
/// Sets `is_trigger`.
/// @warning Currently calls `Physics_SetBodySimulationState(!is_trigger)`, disabling the body instead of toggling sensor mode.
void Collider_SetTrigger(Entity entity, bool is_trigger);



// --- Camera setters and functions ---

/// Builds the perspective projection matrix (`fov` in degrees; defaults to 60 deg, near 0.1, far +1000 if invalid).
Matrix4 Camera_GetProjectionMatrix(CameraComponent* cam);
/// Unprojects top-left screen coordinates into a normalized world-space ray.
Ray Camera_ScreenPointToRay(CameraComponent* cam, Transform* cam_transform, float mouse_x, float mouse_y);
/// Projects a world-space point into top-left pixel coordinates; returns `(-9999, -9999)` if behind the camera.
Vector2 Camera_WorldToScreenPoint(CameraComponent* cam, Transform* cam_transform, Vector3 world_pos);
/// Sets vertical field of view in degrees.
void Camera_SetFOV(CameraComponent* cam, float FOV);
/// Sets the normalized viewport rectangle in `[0, 1]` with `(0, 0)` at top-left.
void Camera_SetViewportRect(CameraComponent* cam, float x, float y, float width, float height);
void Camera_SetCullingMask(CameraComponent* cam, uint32_t mask);
uint32_t Camera_GetCullingMask(CameraComponent* cam);
void Camera_AddLayerToMask(CameraComponent* cam, uint8_t layer_index);
void Camera_RemoveLayerFromMask(CameraComponent* cam, uint8_t layer_index);
bool Camera_HasCullingLayer(CameraComponent* cam, uint8_t layer_index);



// --- Mesh Renderable setters ---

void MeshRenderer_SetMesh(MeshRendererComponent* r, Mesh* mesh);
void MeshRenderer_SetMaterial(MeshRendererComponent* r, Material* material);



// --- Skinned Mesh Renderable setters ---

void SkinnedMeshRenderer_SetMesh(SkinnedMeshRendererComponent* r, SkinnedMesh* mesh);
void SkinnedMeshRenderer_SetMaterial(SkinnedMeshRendererComponent* r, Material* material);
void SkinnedMeshRenderer_SetRootAnimator(SkinnedMeshRendererComponent* r, Entity root);



// --- Animator setters ---

void Animator_SetSkeleton(Entity entity, Skeleton* skeleton);
void Animator_SetClip(Entity entity, AnimationClip* clip);



// --- Line Renderer Function ---

void LineRenderer_AddPoint(LineRendererComponent* line, Vector3 point);
void LineRenderer_ClearPoints(LineRendererComponent* line);
void LineRenderer_SetPoint(LineRendererComponent* line, uint32_t index, Vector3 point);
Vector3 LineRenderer_GetPoint(LineRendererComponent* line, uint32_t index);
void LineRenderer_SetPoints(LineRendererComponent* line, Vector3* points, uint32_t count);



// --- Sprite Renderer Function ---

void SpriteRenderer_SetSprite(SpriteRendererComponent* comp, Texture* sprite);



// --- Text Renderer Functions ---

void TextRenderer_ReleaseResources(Entity entity);



// --- Reflection Probe Functions ---
// All setters clamp inputs where needed and mark the probe dirty for re-capture.

void ReflectionProbe_SetBoxExtents(ReflectionProbeComponent* probe, Vector3 extents);
void ReflectionProbe_SetBlendDistance(ReflectionProbeComponent* probe, float blend_distance);
void ReflectionProbe_SetPriority(ReflectionProbeComponent* probe, int32_t priority);
/// Sets capture resolution, clamped to `[32, 512]`, and marks the probe dirty.
void ReflectionProbe_SetCaptureResolution(ReflectionProbeComponent* probe, uint32_t resolution);
void ReflectionProbe_MarkDirty(ReflectionProbeComponent* probe);



// --- UI Canvas Functions ---

void UICanvas_SetActive(Entity entity, bool active);
void UICanvas_SetScaleMode(Entity entity, UICanvasScaleMode mode);
void UICanvas_SetReferenceResolution(Entity entity, Vector2 resolution);
void UICanvas_SetMatchWidthOrHeight(Entity entity, float match);



// --- UI Rect Transform Functions ---

void RectTransform_MarkDirty(Entity entity);
void RectTransform_SetAnchoredPosition(Entity entity, Vector2 position);
void RectTransform_SetSizeDelta(Entity entity, Vector2 size);
void RectTransform_SetAnchors(Entity entity, Vector2 min, Vector2 max);
void RectTransform_SetPivot(Entity entity, Vector2 pivot);



// --- UI Text Transform Functions ---

/// Copies up to 255 characters into `text` (NULL clears it).
void UIText_SetText(Entity entity, const char* text);
void UIText_SetFont(Entity entity, Font* font);





#endif