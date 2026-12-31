#ifndef ENGINE_RUNTIME_H
#define ENGINE_RUNTIME_H


#include "Prism.h"
#include "engine_render_thread.h"
#include <stdint.h>



/// Callback invoked once per frame before scene updates.
typedef void (*EngineUpdateCallback)(void);

/// Callback invoked during native modal move/resize loops.
typedef void (*EngineModalCallback)(void*);



/// Modal and pre-update callback state.
typedef struct EngineModalState
{
    EngineUpdateCallback pre_update_callback;
    EngineModalCallback callback;
    void* userdata;
    bool is_active;
    bool update_performed;
} EngineModalState;



/// Render worker thread, frame queue, and latest stats state.
typedef struct RenderWorkerState
{
    RenderFrameQueue frame_queue;
    Renderer* backend_renderer; ///< Owned single-threaded backend when `engine->renderer` is wrapped by the runtime proxy.
    uint64_t frame_counter;
    uint64_t last_applied_frame;
    RenderStats latest_stats;
    PlatformThread* thread;
    PlatformMutex* start_mutex;
    PlatformCondition* start_condition;
    bool is_ready;
    bool has_failed;
} RenderWorkerState;



/// Configuration for hosting the engine inside an external application that owns the window, events, and GL context.
typedef struct EngineHostDesc
{
    GraphicsAPI api;
    Render_LoadProcFn load_proc;      ///< Loader for functions from the host's current GL context.
    uint32_t width;                   ///< Initial viewport width in pixels.
    uint32_t height;
    uint32_t target_fps;              ///< Target frame rate cap; 0 lets the host pace frames.
    bool use_internal_ui;             ///< False when the host drives its own Dear ImGui.
    const char* engine_assets_root;   ///< Directory containing `assets/shaders`; NULL uses working directory (copied on init).
    void (*set_mouse_capture)(bool captured, void* user_data);   ///< Optional hook called when scripts capture/release the mouse.
    void* user_data;
} EngineHostDesc;



/// Temporary camera replacing the scene's cameras when rendering without an entity.
typedef struct EngineCameraOverride
{
    Vector3 position;
    Quaternion rotation;
    float fov;              ///< Vertical field of view in degrees.
    float near_z;
    float far_z;
    uint32_t culling_masks; ///< Layer bitmask to render.
} EngineCameraOverride;



/// Runtime state for hosted mode (no window; renders synchronously into `output_target`).
typedef struct EngineHostState
{
    RenderTargetHandle output_target;
    uint32_t viewport_width;
    uint32_t viewport_height;

    // Scripts capture the mouse through the host, which owns the window
    bool mouse_captured;
    void (*set_mouse_capture)(bool captured, void* user_data);
    void* user_data;
    
    // When set, frames are rendered from camera_override instead of the scene's cameras
    bool has_camera_override;
    EngineCameraOverride camera_override;
} EngineHostState;



/// Top-level engine runtime instance.
typedef struct PrismEngine
{
    // Key pointers
    Window* window;
    Renderer* renderer;
    Scene* active_scene;
    AssetManager* asset_manager;

    // Core State
    bool is_running;
    bool is_simulating;
    float accumulator;
    uint32_t target_fps;
    
    // Sub systems
    EngineModalState modal;
    RenderWorkerState render_worker;

    // Hosted mode. Host is only used when is_hosted is set
    bool is_hosted;
    EngineHostState host;

} PrismEngine;



/// Camera entity ID paired with its sort order.
typedef struct ActiveCamera
{
    uint32_t entity_id;
    int render_order;
} ActiveCamera;





// ----- Core functions (engine_core.c) -----

/// Initializes platform window, renderer, UI, assets, audio, input, time, and the render worker thread.
/// @return false if `engine` is NULL or if window, renderer, or subsystem initialization fails (cleans up on failure after renderer init).
bool Engine_Init(PrismEngine* engine, const char* window_title, uint32_t window_width, uint32_t window_height, uint32_t target_fps, GraphicsAPI api);

/// Shuts down audio, render thread/backend, assets, UI, frame queue, and window (safe on partially initialized or NULL `engine`).
void Engine_Shutdown(PrismEngine* engine);

/// Sets the active scene, attaching `engine->asset_manager` if the scene lacks one (no-op if either pointer is NULL).
void Engine_SetActiveScene(PrismEngine* engine, Scene* active_scene);





// ----- Loop functions (engine_loop.c) -----

/// Routes one platform event to UI, input, and window/close state (no-op if either pointer is NULL).
/// Hosted applications push events through this instead of polling internally.
void Engine_ProcessEvent(PrismEngine* engine, Event* e);

/// Registers a callback invoked before scene updates each frame (no-op if `engine` is NULL).
void Engine_SetPreUpdateCallback(PrismEngine* engine, EngineUpdateCallback callback);

/// Registers a callback invoked during native modal move/resize loops (no-op if `engine` is NULL).
void Engine_SetModalCallback(PrismEngine* engine, EngineModalCallback callback, void* userdata);

/// Enables or disables physics and script updates (`false` still refreshes transforms, bounds, lines, and text; no-op if `engine` is NULL).
void Engine_SetSimulationMode(PrismEngine* engine, bool is_simulating);

/// Advances time, polls events (non-hosted), begins an immediate UI frame, and updates scene state.
/// No-op if `engine` or `engine->active_scene` is NULL.
void Engine_Update(PrismEngine* engine);

/// Applies completed render results, submits a new frame (or discards UI when minimized), flushes destroy queue, and updates input.
/// No-op if `engine` or `engine->active_scene` is NULL.
void Engine_Render(PrismEngine* engine);

/// Runs the blocking `Engine_Update`/`Engine_Render` loop until `engine->is_running` becomes false.
/// No-op if `engine` or `engine->active_scene` is NULL.
void Engine_Run(PrismEngine* engine);





// ----- Hosted functions (engine_host.c) -----

/// Initializes the engine on the host's current OpenGL context with an offscreen render target and no window/worker thread.
/// @return false if `desc` is invalid, API is not OpenGL, `load_proc` is NULL, or initialization fails.
bool Engine_InitHosted(PrismEngine* engine, const EngineHostDesc* desc);

/// Sets the hosted viewport size in pixels (ignored when not hosted or either dimension is 0).
/// Render targets resize on the next rendered frame.
void Engine_SetViewportSize(PrismEngine* engine, uint32_t width, uint32_t height);

/// Returns the backend-native color texture handle the hosted engine renders into (`GLuint` on OpenGL), or 0.
uintptr_t Engine_GetOutputTexture(PrismEngine* engine);

/// Renders from `camera` instead of the scene's cameras (NULL restores scene cameras; ignored when not hosted).
void Engine_SetCameraOverride(PrismEngine* engine, const EngineCameraOverride* camera);





// ----- Rendering functions -----

/// Gathers active directional, point, and spot lights into the caller-provided arrays and links them from `lighting`.
/// Converts spot-light cone angles from degrees to cosines (no-op if `scene` or `lighting` is NULL).
void Engine_GatherSceneLights(PrismEngine* engine, Scene* scene, RenderLighting* lighting, DirectionalLightData* dir_lights, uint32_t max_dir, PointLightData* point_lights, uint32_t max_point, SpotLightData* spot_lights, uint32_t max_spot);

/// Gathers up to `max_probes` (clamped to `(0, 16]`) highest-priority active reflection probes into `probes`.
/// Marks probes dirty if moved and updates `last_capture_position` immediately upon selection (no-op if `scene`, `lighting`, or `probes` is NULL).
void Engine_GatherReflectionProbes(PrismEngine* engine, Scene* scene, RenderLighting* lighting, ReflectionProbeData* probes, uint32_t max_probes);

/// Applies frame stats and matching-revision reflection probe capture results back onto `scene`.
void Engine_ApplyFrameResults(PrismEngine* engine, Scene* scene, const RenderFrameResult* result);

/// Collects active cameras in `scene` and sorts them ascending by `render_order` (0 if `scene` or `active_cameras` is NULL).
/// @pre `active_cameras` must hold at least `MAX_ENTITIES` entries.
uint32_t Engine_GatherAndSortCameras(PrismEngine* engine, Scene* scene, ActiveCamera* active_cameras);

/// Extracts active, layer-matching static/skinned meshes, lines, sprites, and text into `frame` (up to `max_items`).
/// @note Spatial frustum culling is deferred to the renderer. Text `size_scale` is clamped to `<= 2.0f`.
/// @return Number of items appended to `frame`.
uint32_t Engine_GatherVisibleGeometry(PrismEngine* engine, Scene* scene, Vector3 cam_pos, uint32_t culling_masks, RenderFrame* frame, uint32_t max_items);

/// Resets and populates `frame` with lighting, probes, cameras, and visible geometry from `scene`.
/// @note Updates camera viewport dimensions to match the engine output size.
void Engine_BuildRenderFrame(PrismEngine* engine, Scene* scene, RenderFrame* frame);

/// Builds and submits an immutable world + retained/immediate UI snapshot (renders inline when hosted).
void Engine_RenderScene(PrismEngine* engine);





// ----- Utility functions -----

/// Returns the main window handle (NULL in headless/hosted mode or if `engine` is NULL).
Window* Engine_GetMainWindow(PrismEngine* engine);

/// Returns the active renderer (may be the thread-forwarding proxy; NULL if `engine` is NULL).
Renderer* Engine_GetRenderer(PrismEngine* engine);

/// Returns the engine's asset manager (NULL if `engine` is NULL).
AssetManager* Engine_GetAssetManager(PrismEngine* engine);

/// Returns stats and latest resolved GPU timings from the last applied completed frame (zeroed if `engine` is NULL).
RenderStats Engine_GetRenderStats(PrismEngine* engine);

/// Captures the mouse (delegating to the host callback in hosted mode; no-op if `engine` is NULL).
void Engine_CaptureMouse(PrismEngine* engine);

/// Releases mouse capture and warps the cursor to window center (non-hosted; no-op if `engine` is NULL).
void Engine_ReleaseMouse(PrismEngine* engine);

/// Returns whether the mouse is currently captured (false if `engine` is NULL).
bool Engine_IsMouseCaptured(PrismEngine* engine);

/// Sets the engine target FPS and forwards it to `Time_SetTargetFPS` (no-op if `engine` is NULL).
void Engine_SetTargetFPS(PrismEngine* engine, uint32_t fps);

/// Returns the global target FPS from `Time_GetTargetFPS()` (ignores `engine`).
uint32_t Engine_GetTargetFPS(PrismEngine* engine);

/// Writes the active output dimensions (hosted viewport or window size) into non-NULL `width`/`height` pointers.
void Engine_GetOutputSize(PrismEngine* engine, uint32_t* width, uint32_t* height);





#endif // ENGINE_RUNTIME_H