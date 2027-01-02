#pragma once

#include "Entity.hpp"
#include "core/Log.hpp"
#include "core/Math.hpp"
#include "PrismAPI.hpp"
#include <cstdint>


#define MAX_MATERIAL_SLOTS 256


namespace Prism
{

    // ==========================================
    // Transform Wrapper
    // ==========================================

    /// Local and cached world transform mirrored to the C `Transform` struct.
    struct PRISM_API Transform
    {
    public:
        Prism::Entity entity;   ///< The Entity that this component is attached to.
        Prism::Vector3 local_position;
        Prism::Vector3 local_rotation_euler; ///< Euler angles `(pitch, yaw, roll)` in radians.
        Prism::Quaternion local_rotation;
        Prism::Vector3 local_scale;

    private:
        Prism::Matrix4 world_matrix;
        uint32_t parent_id;
        uint32_t child_id;
        uint32_t next_sib_id;
        uint32_t prev_sib_id;
        bool is_dirty;

    public:
        void SetLocalPosition(const Prism::Vector3& pos);
        /// Sets local rotation from Euler angles in radians.
        void SetLocalRotationEuler(const Prism::Vector3& euler);
        void SetLocalRotation(const Prism::Quaternion& rot);
        void SetLocalScale(const Prism::Vector3& scale);

        /// Sets world-space position relative to the current parent.
        void SetGlobalPosition(const Prism::Vector3& pos);
        /// Sets world-space rotation from Euler angles in radians relative to the current parent.
        void SetGlobalRotationEuler(const Prism::Vector3& euler);
        void SetGlobalRotation(const Prism::Quaternion& rot);
        void SetGlobalScale(const Prism::Vector3& scale);

        void Translate(const Prism::Vector3& translation);
        /// Adds `euler_addition` (radians) to the current local Euler rotation.
        void RotateEuler(const Prism::Vector3& euler_addition);

        Prism::Vector3 GetLocalPosition();
        Prism::Vector3 GetGlobalPosition();
        Prism::Vector3 GetGlobalScale();
        Prism::Quaternion GetGlobalRotation();
        Prism::Matrix4 GetWorldMatrix();

        Prism::Vector3 GetForwardVector();
        Prism::Vector3 GetRightVector();
        Prism::Vector3 GetUpVector();
    };



    // ==========================================
    // Point Light Component Wrapper
    // ==========================================

    /// Directional, point, or spot light component.
    struct PRISM_API LightComponent
    {
        Prism::Entity entity;   ///< The Entity that this component is attached to.
        bool is_active;
        LightType type;
        Prism::Color color;
        float intensity;

        float ambient_strength;
        
        float constant;
        float linear;
        float quadratic;

        float inner_cut_off;   ///< Spot light inner cone half-angle in degrees.
        float outer_cut_off;   ///< Spot light outer cone half-angle in degrees.

        float shadow_box_size;   ///< Orthographic half-size for single-map directional shadows (<= 0 falls back to 20.0f).

        // Cascaded shadow maps (directional lights only).
        uint8_t shadow_cascade_count;
        float shadow_max_distance;
        float cascade_split_lambda;
        float cascade_blend_fraction;

        bool casts_shadows;


        void SetActive(bool active) { this->is_active = active; }
        bool IsActive() const { return this->is_active; }


        /// Enables cascaded shadow maps (clamping `cascade_count` to `[2, 4]`).
        void SetCascadedShadows(uint8_t cascade_count, float max_distance, float split_lambda = 0.5f, float blend_fraction = 0.12f);
        /// Reverts directional shadows to a single shadow map (`shadow_cascade_count = 1`).
        void DisableCascadedShadows();
    };



    // ==========================================
    // Mesh Render Component Wrapper
    // ==========================================

    /// Attaches a static mesh and material for rendering.
    struct PRISM_API MeshRendererComponent
    {
        Prism::Entity entity;   ///< The Entity that this component is attached to.
        bool is_active;
    private:
        void* raw_mesh_ptr;
        void* raw_material_ptr;
    public:
        bool casts_shadows;
        bool receives_shadows;


        void SetActive(bool active) { this->is_active = active; }
        bool IsActive() const { return this->is_active; }

        void SetMesh(Prism::Mesh mesh);
        void SetMaterial(Prism::Material material);

        Prism::Mesh GetMesh() const { return Prism::Mesh(this->raw_mesh_ptr); }
        Prism::Material GetMaterial() const { return Prism::Material(this->raw_material_ptr); }
    };



    // ==========================================
    // Skinned Mesh Render Component Wrapper
    // ==========================================

    /// Attaches a skinned mesh, material, and driving animator entity.
    struct PRISM_API SkinnedMeshRendererComponent
    {
        Prism::Entity entity;   ///< The Entity that this component is attached to.
        bool is_active;
    private:
        void* raw_mesh_ptr;
        void* raw_material_ptr;
    public:
        bool casts_shadows;
        bool receives_shadows;
    private:
        Prism::Entity root_animator;


    public:
        void SetActive(bool active) { this->is_active = active; }
        bool IsActive() const { return this->is_active; }

        void SetMesh(Prism::SkinnedMesh mesh);
        void SetMaterial(Prism::Material material);

        Prism::SkinnedMesh GetMesh() const { return Prism::SkinnedMesh(this->raw_mesh_ptr); }
        Prism::Material GetMaterial() const { return Prism::Material(this->raw_material_ptr); }

        void SetRootAnimator(Prism::Entity entity);
    };



    // ==========================================
    // Camera Component Wrapper
    // ==========================================

    /// Bitmask of buffers cleared by a camera before drawing.
    enum class CameraClearFlags : uint32_t
    {
        None    = 0,
        Color   = 1 << 0,
        Depth   = 1 << 1,
        Stencil = 1 << 2
    };


    inline constexpr CameraClearFlags operator|(CameraClearFlags a, CameraClearFlags b) {
        return static_cast<CameraClearFlags>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
    }
    inline constexpr CameraClearFlags operator&(CameraClearFlags a, CameraClearFlags b) {
        return static_cast<CameraClearFlags>(static_cast<uint32_t>(a) & static_cast<uint32_t>(b));
    }
    inline constexpr CameraClearFlags operator^(CameraClearFlags a, CameraClearFlags b) {
        return static_cast<CameraClearFlags>(static_cast<uint32_t>(a) ^ static_cast<uint32_t>(b));
    }
    inline constexpr CameraClearFlags operator~(CameraClearFlags a) {
        return static_cast<CameraClearFlags>(~static_cast<uint32_t>(a));
    }
    inline CameraClearFlags& operator|=(CameraClearFlags& a, CameraClearFlags b) {
        a = a | b;
        return a;
    }
    inline CameraClearFlags& operator&=(CameraClearFlags& a, CameraClearFlags b) {
        a = a & b;
        return a;
    }


    /// Perspective camera component defining a render view and layer culling mask.
    struct PRISM_API CameraComponent
    {
        Prism::Entity entity;   ///< The Entity that this component is attached to.
        bool is_active;
        float fov;              ///< Vertical field of view in degrees (falls back to 60 if <= 0).
        float nearZ;
        float farZ;
        uint32_t culling_masks;
        int render_order;       ///< Lower values render first.
        CameraClearFlags clear_flags;
        float viewport_rect_x;      ///< Normalized left edge in `[0, 1]` (0 = left edge of output).
        float viewport_rect_y;      ///< Normalized top edge in `[0, 1]` (0 = top edge of output).
        float viewport_rect_width;  ///< Normalized width in `[0, 1]` (default `1.0f`).
        float viewport_rect_height; ///< Normalized height in `[0, 1]` (default `1.0f`).
        uint32_t viewport_x;        ///< Resolved pixel left edge, updated each frame from `viewport_rect_x`.
        uint32_t viewport_y;        ///< Resolved pixel top edge, updated each frame from `viewport_rect_y`.
        uint32_t viewport_width;    ///< Resolved pixel width, updated each frame from `viewport_rect_width`.
        uint32_t viewport_height;   ///< Resolved pixel height, updated each frame from `viewport_rect_height`.


        void SetActive(bool active) { this->is_active = active; }
        bool IsActive() const { return this->is_active; }

        Prism::Matrix4 GetProjectionMatrix() const;
        Prism::Ray ScreenPointToRay(const Prism::Vector2& screenPoint) const;
        Prism::Vector2 WorldToScreenPoint(const Prism::Vector3& worldPosition) const;

        void SetCullingMask(uint32_t mask);
        void AddLayerToMask(uint8_t layer_index);
        void RemoveLayerFromMask(uint8_t layer_index);
        bool HasCullingLayer(uint8_t layer_index) const;
        /// Sets the normalized viewport rectangle in `[0, 1]` with `(0, 0)` at top-left.
        void SetViewportRect(float x, float y, float width, float height);
        /// Sets the normalized top-left viewport origin in `[0, 1]`.
        void SetViewportPosition(float x, float y);
        /// Sets the normalized viewport size in `[0, 1]`.
        void SetViewportSize(float width, float height);
        void SetFOV(float fov);
    };



    // ==========================================
    // Rigidbody Wrapper
    // ==========================================
    
    /// Force application mode for `RigidbodyComponent::AddForce*`.
    enum class ForceMode
    {
        Force,
        Acceleration,
        Impulse,
        VelocityChange
    };

    /// Dynamic or kinematic rigidbody component paired with a collider.
    struct PRISM_API RigidbodyComponent
    {
        Prism::Entity owner;   ///< The Entity that this component is attached to.
        bool is_active;
    private:
        float mass;
        float linear_drag;
        float angular_drag;
        bool use_gravity;
        bool is_kinematic;

        bool freeze_rot_x;
        bool freeze_rot_y;
        bool freeze_rot_z;


    public:
        void SetActive(bool active) { this->is_active = active; }
        bool IsActive() const { return this->is_active; }

        void SetMass(float mass);
        void SetLinearDrag(float linear_drag);
        void SetAngularDrag(float angular_drag);
        void SetGravity(bool use_gravity);
        void SetKinematic(bool kinematic);
        void SetFreezeRotation(bool freeze_x, bool freeze_y, bool freeze_z);

        float GetMass() { return this->mass; }
        float GetLinearDrag() { return this->linear_drag; }
        float GetAngularDrag() { return this->angular_drag; }
        bool GetGravity() { return this->use_gravity; }
        bool GetKinematic() { return this->is_kinematic; }
        bool GetFreezeRotationX() { return this->freeze_rot_x; }
        bool GetFreezeRotationY() { return this->freeze_rot_y; }
        bool GetFreezeRotationZ() { return this->freeze_rot_z; }
        
        /// Sets the collider's linear velocity (note: takes a non-const reference).
        void SetLinearVelocity(Prism::Vector3& velocity);
        void MovePosition(const Prism::Vector3& position);
        void AddForce(const Prism::Vector3& force, ForceMode mode = ForceMode::Force);
        void AddForceAtPosition(const Prism::Vector3& force, const Prism::Vector3& worldPoint, ForceMode mode = ForceMode::Force);
    };



    // ==========================================
    // Collider Wrapper
    // ==========================================

    #define MAX_COLLISION_OVERLAPS 16

    // Enum for collider types
    enum class ColliderType
    {
        COLLIDER_BOX,
        COLLIDER_SPHERE,
        COLLIDER_MESH
    };


    /// Built-in and user-defined single collision layer bit.
    enum class CollisionLayer
    {
        COLLISION_LAYER_NONE      = 0,
        COLLISION_LAYER_DEFAULT   = (1 << 0),  // Standard colliders
        COLLISION_LAYER_TRIGGER   = (1 << 1),  // Invisible triggers


        // User defined layers

        COLLISION_LAYER_USER_1    = (1 << 2),
        COLLISION_LAYER_USER_2    = (1 << 3),
        COLLISION_LAYER_USER_3    = (1 << 4),
        COLLISION_LAYER_USER_4    = (1 << 5),
        COLLISION_LAYER_USER_5    = (1 << 6),
        COLLISION_LAYER_USER_6    = (1 << 7),
        COLLISION_LAYER_USER_7    = (1 << 8),
        COLLISION_LAYER_USER_8    = (1 << 9),
        COLLISION_LAYER_USER_9    = (1 << 10),
        COLLISION_LAYER_USER_10   = (1 << 11),
        COLLISION_LAYER_USER_11   = (1 << 12),
        COLLISION_LAYER_USER_12   = (1 << 13),
        COLLISION_LAYER_USER_13   = (1 << 14)
    };


    /// Bitmask of collision layers a collider interacts with (combine with bitwise OR).
    enum class CollisionMask
    {
        COLLISION_MASK_NONE      = 0,
        COLLISION_MASK_DEFAULT   = (1 << 0),
        COLLISION_MASK_TRIGGER   = (1 << 1),

        COLLISION_MASK_USER_1    = (1 << 2),
        COLLISION_MASK_USER_2    = (1 << 3),
        COLLISION_MASK_USER_3    = (1 << 4),
        COLLISION_MASK_USER_4    = (1 << 5),
        COLLISION_MASK_USER_5    = (1 << 6),
        COLLISION_MASK_USER_6    = (1 << 7),
        COLLISION_MASK_USER_7    = (1 << 8),
        COLLISION_MASK_USER_8    = (1 << 9),
        COLLISION_MASK_USER_9    = (1 << 10),
        COLLISION_MASK_USER_10   = (1 << 11),
        COLLISION_MASK_USER_11   = (1 << 12),
        COLLISION_MASK_USER_12   = (1 << 13),
        COLLISION_MASK_USER_13   = (1 << 14),
        
        COLLISION_MASK_ALL       = -1
    };


    constexpr CollisionMask operator~(CollisionMask mask) noexcept {
        return static_cast<CollisionMask>(~static_cast<int>(mask));
    }

    constexpr CollisionMask operator|(CollisionMask lhs, CollisionMask rhs) noexcept {
        return static_cast<CollisionMask>(static_cast<int>(lhs) | static_cast<int>(rhs));
    }

    constexpr CollisionMask operator&(CollisionMask lhs, CollisionMask rhs) noexcept {
        return static_cast<CollisionMask>(static_cast<int>(lhs) & static_cast<int>(rhs));
    }
    
    constexpr CollisionMask& operator|=(CollisionMask& lhs, CollisionMask rhs) noexcept {
        lhs = lhs | rhs;
        return lhs;
    }

    constexpr CollisionMask& operator&=(CollisionMask& lhs, CollisionMask rhs) noexcept {
        lhs = lhs & rhs;
        return lhs;
    }


    /// Base physics collider component (use `BoxColliderComponent`, `SphereColliderComponent`, or `MeshColliderComponent` to add).
    struct PRISM_API ColliderComponent
    {
    public:
        Prism::Entity owner;   ///< The Entity that this component is attached to.
        bool is_active;
        int type;
        bool is_trigger;
        bool is_convex;
    private:
        void* physics_handle;
        void* raw_mesh_ptr;
    public:
        Prism::Vector3 extents;
        float radius;
        Prism::Vector3 mesh_scale;
    private:
        uint32_t touching_entities[MAX_COLLISION_OVERLAPS];
        uint32_t touching_count;

        CollisionLayer collision_layer;
        CollisionMask collision_mask;

    public:
        void SetActive(bool active) { this->is_active = active; }
        bool IsActive() const { return this->is_active; }

        void SetLayerAndMask(CollisionLayer layer, CollisionMask mask);
        void SetTrigger(bool is_trigger);
        void SetConvex(bool is_convex);
    };



    /// Box collider view over `ColliderComponent`.
    struct PRISM_API BoxColliderComponent : public ColliderComponent
    {
        /// Sets the collider's full box size (width, height, depth; halved internally for Box3D).
        void SetBoxExtents(const Prism::Vector3& new_extents);
    };



    /// Sphere collider view over `ColliderComponent`.
    struct PRISM_API SphereColliderComponent : public ColliderComponent
    {
        void SetSphereRadius(float new_radius);
    };



    /// Mesh collider view over `ColliderComponent`.
    struct PRISM_API MeshColliderComponent : public ColliderComponent
    {
        void SetMeshScale(const Prism::Vector3& new_scale);
        void SetMesh(Prism::Mesh mesh, bool is_convex);
    };



    // ==========================================
    // Audio Listener Wrapper
    // ==========================================

    /// Listens and plays scene audio
    struct PRISM_API AudioListenerComponent 
    {
        Prism::Entity entity;   ///< The Entity that this component is attached to.
        bool is_active = true;


        void SetActive(bool active) { this->is_active = active; }
        bool IsActive() const { return this->is_active; }
    };



    // ==========================================
    // Audio Source Wrapper
    // ==========================================

    /// A source of audio that can play attached audio clips
    struct PRISM_API AudioSourceComponent 
    {
        Prism::Entity entity;   ///< The Entity that this component is attached to.
        bool is_active = true;
        Prism::AudioClip clip;  ///< The loaded audio clip
        
        float volume = 1.0f;
        float pitch = 1.0f;
        
        bool loop = false;
        bool play_on_awake = true;
        bool is_playing = false;
        
        // 3D Settings
        bool is_spatial = true;
        float min_distance = 1.0f;
        float max_distance = 50.0f;


        void SetActive(bool active) { this->is_active = active; }
        bool IsActive() const { return this->is_active; }

        void SetVolume(float vol) { this->volume = vol; }
        void SetPitch(float p) { this->pitch = p; }
        void SetLoop(bool l) { this->loop = l; }
        void SetSpatial(bool spatial) { this->is_spatial = spatial; }
        void SetDistances(float min_dist, float max_dist) { this->min_distance = min_dist; this->max_distance = max_dist; }

        /// Flags playback to start on the next scene audio update.
        void Play() { is_playing = true; }
        /// Flags playback to stop on the next scene audio update.
        void Stop() { is_playing = false; }
    };



    // ==========================================
    // Animator Wrapper
    // ==========================================

    /// Drives skeletal animation playback for a skeleton and animation clip.
    struct PRISM_API AnimatorComponent
    {
    public:
        Prism::Entity entity;   ///< The Entity that this component is attached to.
        bool is_active;
        
        void* raw_skeleton;
        void* raw_current_clip;
        
        float current_time_ticks;
        bool is_playing;
        float playback_speed;

    private:
        Prism::Matrix4* final_bone_matrices;


    public:
        void SetActive(bool active) { this->is_active = active; }
        bool IsActive() const { return this->is_active; }

        void SetSkeleton(void* raw_skeleton);
        void SetClip(Prism::AnimationClip clip);


        // Animation Controls

        void Play() { this->is_playing = true; }
        void Pause() { this->is_playing = false; }
        void Stop() { this->is_playing = false; this->current_time_ticks = 0.0f; }
        void SetPlaybackSpeed(float speed) { this->playback_speed = speed; }
    };



    // ==========================================
    // Bone Attachment Wrapper
    // ==========================================

    /// The bone structure of a skinned mesh
    struct PRISM_API BoneAttachmentComponent
    {
    public:
        Prism::Entity owner;
        bool is_active;
        int target_bone_index;
    private:
        Prism::Matrix4 local_offset;


    public:
        void SetActive(bool active) { this->is_active = active; }
        bool IsActive() const { return this->is_active; }

        /// Sets `local_offset` from position, Euler angles in radians, and scale.
        void SetLocalOffset(const Prism::Vector3& position, const Prism::Vector3& rotationEuler, const Prism::Vector3& scale);
        void SetOffsetMatrix(const Prism::Matrix4& offset) { this->local_offset = offset; }

        Prism::Matrix4 GetOffsetMatrix() const { return this->local_offset; }
        Prism::Vector3 GetLocalOffsetPosition() const { return Prism::Vector3(this->local_offset.m03, this->local_offset.m13, this->local_offset.m23); }
        Prism::Vector3 GetLocalOffsetRotationEuler() const { return this->local_offset.ToQuaternion().ToEuler(); }
        Prism::Vector3 GetLocalOffsetScale() const {
            float sx = Prism::Vector3::Length(Prism::Vector3(this->local_offset.m00, this->local_offset.m10, this->local_offset.m20));
            float sy = Prism::Vector3::Length(Prism::Vector3(this->local_offset.m01, this->local_offset.m11, this->local_offset.m21));
            float sz = Prism::Vector3::Length(Prism::Vector3(this->local_offset.m02, this->local_offset.m12, this->local_offset.m22));
            return Prism::Vector3(sx, sy, sz);
        }
    };



    // ==========================================
    // Line Renderer Wrapper
    // ==========================================
    
    #define MAX_LINE_POINTS 1024

    /// Renders a polyline strip or loop with interpolated thickness.
    struct PRISM_API LineRendererComponent
    {
    public:
        Prism::Entity entity;   ///< The Entity that this component is attached to.
        bool is_active;
        Prism::Vector3 points[MAX_LINE_POINTS];
        uint32_t point_count;

        float start_thickness;
        float end_thickness;
        Color color;
        bool is_loop;
        bool use_world_space;
    private:
        Mesh* dynamic_mesh;
        Material* material;

    public:
        void AddPoint(const Prism::Vector3& point);
        void SetPoint(uint32_t index, const Prism::Vector3& point);
        void SetPoints(const std::vector<Prism::Vector3>& points);

        uint32_t GetPointCount();
        Prism::Vector3 GetPoint(uint32_t index) const;
        std::vector<Prism::Vector3> GetPoints() const;
        void ClearPoints();

        void SetMaterial(Prism::Material mat);
        Prism::Material GetMaterial() const { return Prism::Material(this->material); }
    };



    // ==========================================
    // Sprite Renderer Wrapper
    // ==========================================

    /// Renders a tinted or textured quad sprite.
    struct PRISM_API SpriteRendererComponent
    {
    public:
        Prism::Entity entity;   ///< The Entity that this component is attached to.
        bool is_active;
        Prism::Color color;
    private:
        void* raw_quad_ptr;
        void* raw_material_ptr;

    public:
        void SetSprite(const Prism::Texture sprite);
        Prism::Material GetMaterial() const { return Prism::Material(this->raw_material_ptr); }
    };



    // ==========================================
    // Text Renderer Wrapper
    // ==========================================

    /// Renders a `TextScope` in 3D space aligned around the entity's origin.
    struct PRISM_API TextRendererComponent
    {
    public:
        Prism::Entity entity;   ///< The Entity that this component is attached to.
        bool is_active;
        Prism::TextScope text_scope;
        float size_scale;                         ///< 0 = hidden, 1 = default size, 2 = double size (clamped when drawn).
        TextHorizontalAlign horizontal_align;
        TextVerticalAlign vertical_align;
        bool is_lit;                              ///< False draws unlit text color; true shades it with scene lights and shadows.
    private:
        void* raw_dynamic_mesh;
        void* raw_material;
        uint32_t layout_hash;
        
    public:
        void SetActive(bool active) { this->is_active = active; }
        bool IsActive() const { return this->is_active; }
    };



    // ==========================================
    // Local Reflection / Irradiance Probe
    // ==========================================

    /// Local IBL reflection/irradiance probe volume.
    struct PRISM_API ReflectionProbeComponent
    {
    public:
        Prism::Entity entity;         ///< The Entity that this component is attached to.
        bool is_active;
        Prism::Vector3 box_extents;   ///< Local half-extents (scaled by entity world scale).
        float blend_distance;
        int32_t priority;
        uint32_t capture_resolution;  ///< Cubemap face resolution in pixels.
        uint32_t revision;            ///< Incremented by `MarkDirty()` to trigger recapture.
    private:
        bool dirty;
        bool captured;

    public:
        void SetActive(bool active) { this->is_active = active; }
        bool IsActive() const { return this->is_active; }
        void SetBoxExtents(const Prism::Vector3& extents);
        void SetBlendDistance(float distance);
        void SetPriority(int32_t new_priority);
        void SetCaptureResolution(uint32_t resolution);
        void MarkDirty();
    };



    // ==========================================
    // UI Canvas Wrapper
    // ==========================================

    /// Scaling mode for a `UICanvasComponent`.
    enum class UICanvasScaleMode
    {
        UI_CANVAS_CONSTANT_PIXEL_SIZE = 0,
        UI_CANVAS_SCALE_WITH_SCREEN_SIZE = 1
    };

    enum class UITextAlignment
    {
        UI_TEXT_ALIGN_LEFT,
        UI_TEXT_ALIGN_CENTER,
        UI_TEXT_ALIGN_RIGHT
    };

    enum class UIButtonState
    {
        UI_BUTTON_STATE_NORMAL,
        UI_BUTTON_STATE_HOVERED,
        UI_BUTTON_STATE_PRESSED,
        UI_BUTTON_STATE_DISABLED
    };



    /// Root retained UI container controlling draw order and layout scaling.
    struct PRISM_API UICanvasComponent
    {
        Prism::Entity entity;   ///< The Entity that this component is attached to.
        bool is_active;
        int sort_order;
        UICanvasScaleMode scale_mode;
        Prism::Vector2 reference_resolution;
        float match_width_or_height;
        bool blocks_raycasts;
        float scale_factor;

        void SetActive(bool active);
        bool IsActive() const { return this->is_active; }
        void SetSortOrder(int order) { this->sort_order = order; }
        void SetScaleMode(UICanvasScaleMode mode);
        void SetReferenceResolution(const Prism::Vector2& resolution);
        void SetMatchWidthOrHeight(float match);
        void SetBlocksRaycasts(bool blocks) { this->blocks_raycasts = blocks; }
    };



    // ==========================================
    // Rect Transform Wrapper
    // ==========================================

    /// 2D layout rectangle required by retained UI components (normalized top-left anchor/pivot coordinates).
    struct PRISM_API RectTransformComponent
    {
        Prism::Entity entity;   ///< The Entity that this component is attached to.
    private:
        Prism::Vector2 anchor_min;
        Prism::Vector2 anchor_max;
        Prism::Vector2 pivot;
        Prism::Vector2 size_delta;
        Prism::Vector2 anchored_position;
    public:
        float screen_x;
        float screen_y;
        float screen_width;
        float screen_height;
    private:
        bool is_dirty;

    public:
        void SetAnchors(const Prism::Vector2& min, const Prism::Vector2& max);
        void SetPivot(const Prism::Vector2& pivot);
        void SetSizeDelta(const Prism::Vector2& size);
        void SetAnchoredPosition(const Prism::Vector2& position);
        void MarkDirty();
        Prism::Vector2 GetAnchorMin() const { return anchor_min; }
        Prism::Vector2 GetAnchorMax() const { return anchor_max; }
        Prism::Vector2 GetPivot() const { return pivot; }
        Prism::Vector2 GetSizeDelta() const { return size_delta; }
        Prism::Vector2 GetAnchoredPosition() const { return anchored_position; }
        Prism::Vector2 GetScreenPosition() const { return Prism::Vector2(screen_x, screen_y); }
        Prism::Vector2 GetScreenSize() const { return Prism::Vector2(screen_width, screen_height); }
    };



    // ==========================================
    // UI Image Wrapper
    // ==========================================

    /// Retained UI overlay image.
    struct PRISM_API UIImageComponent
    {
        Prism::Entity entity;   ///< The Entity that this component is attached to.
        bool is_active;
    private:
        void* raw_texture;
    public:
        Prism::Color color;
        bool raycast_target;

        void SetActive(bool active) { this->is_active = active; }
        bool IsActive() const { return this->is_active; }
        void SetTexture(Prism::Texture texture) { this->raw_texture = texture.GetRaw(); }
        void SetColor(const Prism::Color& color) { this->color = color; }
        void SetRaycastTarget(bool target) { this->raycast_target = target; }
    };



    // ==========================================
    // UI Text Wrapper
    // ==========================================

    /// Retained UI overlay text block.
    struct PRISM_API UITextComponent
    {
        Prism::Entity entity;   ///< The Entity that this component is attached to.
        bool is_active;
    private:
        char text[256];
        void* raw_font;
    public:
        Prism::Color color;
        UITextAlignment alignment;
        float font_size;
        bool wrap;
        bool raycast_target;

        void SetActive(bool active) { this->is_active = active; }
        bool IsActive() const { return this->is_active; }
        void SetText(const std::string& value);
        void SetFont(Prism::Font font);
        std::string GetText() const { return std::string(text); }
    };



    // ==========================================
    // UI Button Wrapper
    // ==========================================
    
    /// Interactable retained UI button with per-state tint colors.
    struct PRISM_API UIButtonComponent
    {
        Prism::Entity entity;   ///< The Entity that this component is attached to.
        bool is_active;
        bool interactable;
        UIButtonState current_state;
        Prism::Color color_normal;
        Prism::Color color_hovered;
        Prism::Color color_pressed;
        Prism::Color color_disabled;
    private:
        bool clicked_this_frame;

    public:
        void SetActive(bool active) { this->is_active = active; }
        bool IsActive() const { return this->is_active; }
        bool WasClicked() const { return this->clicked_this_frame; }
    };

}