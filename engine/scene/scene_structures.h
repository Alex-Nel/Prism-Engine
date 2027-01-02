#ifndef SCENE_STRUCTURES_H
#define SCENE_STRUCTURES_H

#include <stdint.h>

#include "core/font_core.h"
#include "core/resource_core.h"
#include "core/animation_core.h"
#include "core/mesh_core.h"
#include "core/overlay_core.h"

#include "audio/audio.h"
#include "assets/asset_manager.h"

#include "collision_filter.h"
#include "physics_bridge.h"





#define MAX_ENTITIES 32768
#define MAX_NAME_LENGTH 256
#define MAX_SCRIPTS_PER_ENTITY 64
#define MAX_COLLISION_OVERLAPS 16
#define MAX_MATERIAL_SLOTS 256
#define MAX_LINE_POINTS 1024
#define SHADOW_CASCADE_COUNT_DEFAULT 1

#define DEFAULT_ENTITY_LAYER 0
#define DEFAULT_ENTITY_LAYER_MASK (1u << 0)
#define ALL_LAYERS_MASK 0xFFFFFFFF





/// Bitmask flags indicating which components are attached to an entity.
typedef enum
{
    COMPONENT_NONE                     = 0,
    COMPONENT_NAME                     = 1 << 0,
    COMPONENT_TAG                      = 1 << 1,
    COMPONENT_TRANSFORM                = 1 << 2,
    COMPONENT_MESH_RENDERER            = 1 << 3,
    COMPONENT_SKINNED_MESH_RENDERER    = 1 << 4,
    COMPONENT_CAMERA                   = 1 << 5,
    COMPONENT_LIGHT                    = 1 << 6,
    COMPONENT_COLLIDER                 = 1 << 7,
    COMPONENT_RIGIDBODY                = 1 << 8,
    COMPONENT_AUDIO_LISTENER           = 1 << 9,
    COMPONENT_AUDIO_SOURCE             = 1 << 10,
    COMPONENT_ANIMATOR                 = 1 << 11,
    COMPONENT_BONE_ATTACHMENT          = 1 << 12,
    COMPONENT_LINE_RENDERER            = 1 << 13,
    COMPONENT_SPRITE_RENDERER          = 1 << 14,
    COMPONENT_TEXT_RENDERER            = 1 << 15,
    COMPONENT_REFLECTION_PROBE         = 1 << 16,
    COMPONENT_UI_CANVAS                = 1 << 17,
    COMPONENT_UI_RECT_TRANSFORM        = 1 << 18,
    COMPONENT_UI_IMAGE                 = 1 << 19,
    COMPONENT_UI_TEXT                  = 1 << 20,
    COMPONENT_UI_BUTTON                = 1 << 21,
    COMPONENT_SCRIPT                   = 1 << 22
} ComponentMask;





typedef struct Scene Scene;



/// Lightweight handle referencing an entity within a scene.
typedef struct Entity
{
    uint32_t id;   ///< Slot index in the scene's component arrays, or @c ENTITY_NONE if invalid.
    Scene* scene;  ///< Owning scene, or @c NULL if invalid.
} Entity;



/// Sentinel ID representing an invalid or absent entity.
#define ENTITY_NONE (uint32_t) 0xFFFFFFFF





// --- Function pointers for custom scripts ---

/// Script lifecycle callback (Start, Update, FixedUpdate, Destroy, Enable, Disable).
typedef void (*ScriptCallback)(Entity entity, void* instance_data);
/// Callback invoked on physics collision or trigger events.
typedef void (*CollisionCallback)(Entity self, Entity other, void* instance_data);
/// Callback invoked on retained UI pointer events.
typedef void (*PointerCallback)(Entity entity, void* instance_data);





// -------------------------------- //
// --- All Component Structures --- //
// -------------------------------- //


/// Stores an entity's null-terminated display name.
typedef struct NameComponent
{
    char name[MAX_NAME_LENGTH];
} NameComponent;



/// Stores an entity's null-terminated tag string.
typedef struct TagComponent
{
    char tag[MAX_NAME_LENGTH];
} TagComponent;



/// Local and cached world transform plus intrusive scene hierarchy links.
typedef struct Transform
{
    Entity entity;
    Vector3 local_position;
    Vector3 local_rotation_euler;   ///< Euler angles `(pitch, yaw, roll)` in radians.
    Quaternion local_rotation;
    Vector3 local_scale;

    Matrix4 world_matrix;   ///< Cached local-to-world matrix; updated when @c is_dirty is cleared.

    uint32_t parent_id;        ///< Parent entity ID, or @c ENTITY_NONE for root entities.
    uint32_t first_child_id;   ///< First child entity ID, or @c ENTITY_NONE.
    uint32_t next_sibling_id;  ///< Next sibling entity ID, or @c ENTITY_NONE.
    uint32_t prev_sibling_id;  ///< Previous sibling entity ID, or @c ENTITY_NONE.
    
    bool is_dirty;   ///< True when @c world_matrix must be recomputed from local fields.
} Transform;



/// Attaches a static mesh and material for rendering.
typedef struct MeshRendererComponent
{
    Entity entity;
    bool is_active;

    Mesh* mesh;
    Material* material;

    bool casts_shadows;
    bool receives_shadows;
} MeshRendererComponent;



/// Attaches a skinned mesh and material for skeletal rendering.
typedef struct SkinnedMeshRendererComponent
{
    Entity entity;
    bool is_active;

    SkinnedMesh* mesh;
    Material* material;

    bool casts_shadows;
    bool receives_shadows;

    AABB pose_bounds;   ///< World-space bounds updated each frame for frustum culling.

    uint32_t root_animator_entity_id;   ///< Entity ID hosting the driving @c AnimatorComponent.
} SkinnedMeshRendererComponent;



/// Bitmask of buffers cleared by a camera before rendering.
typedef enum CameraClearFlags
{
    CLEAR_NONE    = 0,
    CLEAR_COLOR   = 1 << 0,
    CLEAR_DEPTH   = 1 << 1,
    CLEAR_STENCIL = 1 << 2
} CameraClearFlags;



/// Perspective camera defining a render view and layer filter.
typedef struct CameraComponent
{
    Entity entity;
    bool is_active;
    float fov;   ///< Vertical field of view in degrees (falls back to 60 if <= 0).
    float nearZ; ///< Near clipping plane distance.
    float farZ;  ///< Far clipping plane distance.

    uint32_t culling_masks; ///< Bitmask of entity layers visible to this camera.

    int render_order; ///< Lower values render first.
    CameraClearFlags clear_flags;

    float viewport_rect_x;      ///< Normalized left edge in `[0, 1]` (0 = left edge of output).
    float viewport_rect_y;      ///< Normalized top edge in `[0, 1]` (0 = top edge of output).
    float viewport_rect_width;  ///< Normalized width in `[0, 1]` (default `1.0f`).
    float viewport_rect_height; ///< Normalized height in `[0, 1]` (default `1.0f`).
    
    uint32_t viewport_x;        ///< Resolved pixel left edge, updated each frame from `viewport_rect_x`.
    uint32_t viewport_y;        ///< Resolved pixel top edge, updated each frame from `viewport_rect_y`.
    uint32_t viewport_width;    ///< Resolved pixel width, updated each frame from `viewport_rect_width`.
    uint32_t viewport_height;   ///< Resolved pixel height, updated each frame from `viewport_rect_height`.
} CameraComponent;



/// Light emission type.
typedef enum LightType 
{
    LIGHT_DIRECTIONAL = 0,
    LIGHT_POINT = 1,
    LIGHT_SPOT = 2
} LightType;



/// Directional, point, or spot light component.
typedef struct LightComponent
{
    Entity entity;
    bool is_active;
    LightType type;
    Color color;
    float intensity;

    float ambient_strength;
    
    // Attenuation (falloff) variables for point and spot lights
    float constant;     ///< Constant attenuation term (default 1.0f).
    float linear;       ///< Linear attenuation term; smaller values travel further.
    float quadratic;    ///< Quadratic attenuation term; smaller values travel further.

    // Spot light cone constraints
    float inner_cut_off;   ///< Inner cone half-angle in degrees.
    float outer_cut_off;   ///< Outer cone half-angle in degrees.

    float shadow_box_size;        ///< Orthographic half-size for single-map directional shadows (<= 0 falls back to 20.0f).
    uint8_t shadow_cascade_count; ///< 1 = single map (default), 2-4 = CSM slices up to @c shadow_max_distance.
    float shadow_max_distance;    ///< Maximum shadow distance used for CSM slices.
    float cascade_split_lambda;   ///< 0 = uniform, 1 = logarithmic, 0.5 = practical split.
    float cascade_blend_fraction; ///< 0..1 slice fraction cross-faded at each cascade split (CSM only).
    
    bool casts_shadows;
} LightComponent;



/// Shape type for a physics collider.
typedef enum ColliderType
{
    COLLIDER_BOX,
    COLLIDER_SPHERE,
    COLLIDER_MESH
} ColliderType;



/// Phase of a physics collision or trigger event.
typedef enum
{
    EVENT_ENTER,
    EVENT_STAY,
    EVENT_EXIT
} CollisionEventType;



/// Unified physics collider component supporting box, sphere, and mesh shapes.
typedef struct ColliderComponent
{
    Entity owner;
    bool is_active;
    ColliderType type;
    bool is_trigger;
    bool is_convex;
    
    void* physics_handle;   ///< Opaque handle owned by the physics world.

    Mesh* mesh_ptr;
    Vector3 extents;        ///< Full box size (width, height, depth); halved internally for Box3D.
    float radius;
    Vector3 mesh_scale;

    uint32_t touching_entities[MAX_COLLISION_OVERLAPS];
    uint32_t touching_count;

    CollisionLayer collision_layer;
    CollisionMask collision_mask;
} ColliderComponent;



/// Dynamic or kinematic rigidbody properties paired with a collider.
typedef struct RigidbodyComponent
{
    Entity owner;
    bool is_active;
    float mass;
    float linear_drag;
    float angular_drag;
    bool use_gravity;
    bool is_kinematic;

    bool freeze_rot_x;
    bool freeze_rot_y;
    bool freeze_rot_z;
} RigidbodyComponent;



/// Marks the entity as the active 3D audio listener.
typedef struct AudioListenerComponent
{
    Entity entity;
    bool is_active;
} AudioListenerComponent;



/// Audio playback source supporting 2D and 3D spatialized clips.
typedef struct AudioSourceComponent
{
    Entity entity;
    bool is_active;
    AudioClipHandle clip;
    float volume;
    float pitch;
    
    bool loop;
    bool play_on_awake;
    bool is_playing;
    
    bool is_spatial;    ///< True for 3D spatial audio, false for 2D playback.
    
    // 3D attenuation settings
    float min_distance; ///< Distance where volume attenuation begins.
    float max_distance; ///< Distance where audio reaches silence.
} AudioSourceComponent;



/// Drives skeletal animation playback for a skeleton and clip.
typedef struct AnimatorComponent
{
    Entity entity;
    bool is_active;

    Skeleton* skeleton;
    AnimationClip* current_clip;

    float current_time_ticks;       ///< Current playback position in animation ticks.
    bool is_playing;
    float playback_speed;

    Matrix4* final_bone_matrices;   ///< Per-bone palette written during animation updates.
} AnimatorComponent;



/// Attaches an entity's transform to a specific bone of a parent skeleton.
typedef struct BoneAttachmentComponent
{
    Entity owner;
    bool is_active;
    int target_bone_index;   ///< Index of the target bone in the parent skeleton.
    Matrix4 local_offset;    ///< Local transform offset relative to the target bone.
} BoneAttachmentComponent;



/// Renders a polyline strip or loop with interpolated thickness.
typedef struct LineRendererComponent
{
    Entity entity;
    bool is_active;
    Vector3 points[MAX_LINE_POINTS];
    uint32_t point_count;

    float start_thickness;
    float end_thickness;
    Color color;
    bool is_loop;
    bool use_world_space;

    Mesh* dynamic_mesh;
    Material* material;
} LineRendererComponent;



/// Renders a textured or tinted quad sprite.
typedef struct SpriteRendererComponent
{
    Entity entity;
    bool is_active;
    Color color;

    Mesh* quad;
    Material* material;
} SpriteRendererComponent;



/// World units per pixel of font size (@c font_size 100 is 1 world unit tall at @c size_scale 1).
#define TEXT_RENDERER_UNITS_PER_PIXEL 0.01f

/// Renders a @c TextScope in 3D space aligned around the entity's origin.
typedef struct TextRendererComponent
{
    Entity entity;
    bool is_active;

    TextScope scope;
    float size_scale;                     ///< 0 = hidden, 1 = default size, 2 = double size.
    TextHorizontalAlign horizontal_align;
    TextVerticalAlign vertical_align;
    bool is_lit;                          ///< False draws unlit text color; true shades with scene lights and shadows.
    
    Mesh* dynamic_mesh;
    Material* material;
    uint32_t layout_hash;                 ///< Glyph mesh is rebuilt when this differs from current layout inputs.
} TextRendererComponent;



/// Local IBL volume whose radiance cubemap is captured once and regenerated on @c revision change.
typedef struct ReflectionProbeComponent
{
    Entity entity;
    bool is_active;

    Vector3 box_extents;   ///< Local half-extents of the probe volume (scaled by entity world scale).
    float blend_distance;
    
    int32_t priority;
    uint32_t capture_resolution;   ///< Cubemap face resolution in pixels.
    uint32_t revision;             ///< Increment to trigger recapture.
    
    bool dirty;
    bool captured;
    
    Vector3 last_capture_position;
    EnvironmentMapHandle environment;
} ReflectionProbeComponent;





// --- Retained UI Components ---

/// Scaling strategy used by a @c UICanvasComponent.
typedef enum UICanvasScaleMode
{
    UI_CANVAS_CONSTANT_PIXEL_SIZE = 0,
    UI_CANVAS_SCALE_WITH_SCREEN_SIZE = 1
} UICanvasScaleMode;



/// Horizontal text alignment for a @c UITextComponent.
typedef enum UITextAlignment
{
    UI_TEXT_ALIGN_LEFT,
    UI_TEXT_ALIGN_CENTER,
    UI_TEXT_ALIGN_RIGHT
} UITextAlignment;



/// Visual interaction state of a @c UIButtonComponent.
typedef enum UIButtonState
{
    UI_BUTTON_STATE_NORMAL,
    UI_BUTTON_STATE_HOVERED,
    UI_BUTTON_STATE_PRESSED,
    UI_BUTTON_STATE_DISABLED
} UIButtonState;



/// Pointer event dispatched to retained UI elements.
typedef enum UIPointerEvent
{
    UI_POINTER_ENTER,
    UI_POINTER_EXIT,
    UI_POINTER_DOWN,
    UI_POINTER_UP,
    UI_POINTER_CLICK
} UIPointerEvent;



/// Root container defining layout scaling and draw order for retained UI elements.
typedef struct UICanvasComponent
{
    Entity entity;
    bool is_active;

    int sort_order;
    UICanvasScaleMode scale_mode;
    Vector2 reference_resolution;
    float match_width_or_height;
    bool blocks_raycasts;

    float scale_factor;
} UICanvasComponent;



/// 2D layout rectangle required by every retained UI component.
/// Anchors and pivot use normalized top-left coordinates: (0, 0) top-left, (1, 1) bottom-right.
typedef struct RectTransformComponent
{
    Entity entity;

    // Vector2's are interpreted as:   (0, 0) top left   (1, 1) bottom right
    Vector2 anchor_min;          ///< Normalized minimum anchor bound within the parent rect.
    Vector2 anchor_max;          ///< Normalized maximum anchor bound within the parent rect.
    Vector2 pivot;               ///< Normalized origin point within the element rect.
    Vector2 size_delta;          ///< Absolute width/height when anchors match, or margins/padding when stretched.
    Vector2 anchored_position;   ///< Offset from the anchor point (or stretched rectangle center).

    float screen_x;
    float screen_y;
    float screen_width;
    float screen_height;

    bool is_dirty;
} RectTransformComponent;



/// Retained UI overlay image.
typedef struct UIImageComponent
{
    Entity entity;
    bool is_active;
    Texture* texture;
    Color color;
    bool raycast_target;
} UIImageComponent;



/// Retained UI overlay text block.
typedef struct UITextComponent
{
    Entity entity;
    bool is_active;
    char text[256];
    Font* font;
    Color color;
    UITextAlignment alignment;
    float font_size;
    bool wrap;
    bool raycast_target;
} UITextComponent;



/// Interactable retained UI button with per-state tint colors.
typedef struct UIButtonComponent
{
    Entity entity;
    bool is_active;
    bool interactable;

    UIButtonState current_state;
    Color color_normal;
    Color color_hovered;
    Color color_pressed;
    Color color_disabled;

    bool clicked_this_frame;
} UIButtonComponent;





struct cJSON;

/// Single script attachment with lifecycle, physics, UI pointer, and serialization callbacks.
typedef struct ScriptInstance
{
    Entity entity;
    bool is_active;
    bool is_enabled_internal;
    bool has_started;
    void* instance_data;

    ScriptCallback OnStart;
    ScriptCallback OnUpdate;
    ScriptCallback OnFixedUpdate;
    ScriptCallback OnDestroy;
    ScriptCallback OnEnable;
    ScriptCallback OnDisable;

    CollisionCallback OnTriggerEnter;
    CollisionCallback OnTriggerStay;
    CollisionCallback OnTriggerExit;
    
    CollisionCallback OnCollisionEnter;
    CollisionCallback OnCollisionStay;
    CollisionCallback OnCollisionExit;

    PointerCallback OnPointerEnter;
    PointerCallback OnPointerExit;
    PointerCallback OnPointerDown;
    PointerCallback OnPointerUp;
    PointerCallback OnPointerClick;

    void (*OnSerialize)(Entity entity, void* instance_data, struct cJSON* json);
    void (*OnDeserialize)(Entity entity, void* instance_data, struct cJSON* json);
} ScriptInstance;



/// Holds all script instances attached to an entity.
typedef struct ScriptComponent
{
    ScriptInstance instances[MAX_SCRIPTS_PER_ENTITY];
    uint32_t count;
} ScriptComponent;










// --- Retained UI State ---

/// Sort key pairing a canvas entity ID with its draw order.
typedef struct UICanvasSortEntry
{
    uint32_t entity_id;
    int sort_order;
} UICanvasSortEntry;



/// Per-scene retained UI layout, draw list, and pointer interaction state.
typedef struct RetainedUIState
{
    OverlayDrawList draw_list;
    UICanvasSortEntry canvas_entries[MAX_ENTITIES];
    uint32_t canvas_count;

    uint32_t hovered_entity_id;
    uint32_t pressed_entity_id;
    uint32_t window_width;
    uint32_t window_height;
    bool blocks_pointer;
    bool layout_dirty;
} RetainedUIState;










// --- The Scene Struct ---

/// Flat structure-of-arrays container holding entities, components, UI, physics, and environment state.
typedef struct Scene
{
    uint32_t component_masks[MAX_ENTITIES];
    bool is_active_self[MAX_ENTITIES];
    bool is_active_in_hierarchy[MAX_ENTITIES];
    uint32_t layer_masks[MAX_ENTITIES];
    


    // The scenes component arrays
    
    NameComponent names[MAX_ENTITIES];
    TagComponent tags[MAX_ENTITIES];
    Transform transforms[MAX_ENTITIES];
    MeshRendererComponent mesh_renderers[MAX_ENTITIES];
    SkinnedMeshRendererComponent skinned_mesh_renderers[MAX_ENTITIES];
    CameraComponent cameras[MAX_ENTITIES];
    LightComponent lights[MAX_ENTITIES];
    ColliderComponent colliders[MAX_ENTITIES];
    RigidbodyComponent rigidbodies[MAX_ENTITIES];
    AudioListenerComponent audio_listeners[MAX_ENTITIES];
    AudioSourceComponent audio_sources[MAX_ENTITIES];
    AnimatorComponent animators[MAX_ENTITIES];
    BoneAttachmentComponent bone_attachments[MAX_ENTITIES];
    LineRendererComponent line_renderers[MAX_ENTITIES];
    SpriteRendererComponent sprite_renderers[MAX_ENTITIES];
    TextRendererComponent text_renderers[MAX_ENTITIES];
    ReflectionProbeComponent reflection_probes[MAX_ENTITIES];
    
    UICanvasComponent ui_canvases[MAX_ENTITIES];
    RectTransformComponent ui_rect_transforms[MAX_ENTITIES];
    UIImageComponent ui_images[MAX_ENTITIES];
    UITextComponent ui_texts[MAX_ENTITIES];
    UIButtonComponent ui_buttons[MAX_ENTITIES];
    
    ScriptComponent scripts[MAX_ENTITIES];

    RetainedUIState ui_state;



    // Other Variables for the state of this scene

    AssetManager* asset_manager;      ///< Asset manager used to load and create scene assets.
    uint32_t main_camera_id;
    PhysicsWorldHandle physics_world;
    Vector3 gravity;                  ///< Default {0, -9.81, 0}.



    // Variables for the skybox

    bool has_env_map;
    EnvironmentMap* env_map;
    Color background_color;
    Color ambient_color;
    float ambient_illumination;
    float exposure;                  ///< Values <= 0.001f fall back to 1.0f.



    // Variables for entities to remove

    bool is_pending_destroy[MAX_ENTITIES];
    uint32_t entities_to_destroy[MAX_ENTITIES];
    uint32_t destroy_count;
} Scene;





#endif