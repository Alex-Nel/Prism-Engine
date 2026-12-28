#ifndef ENGINE_RUNTIME_H
#define ENGINE_RUNTIME_H


#include "Prism.h"
#include "engine_render_thread.h"
#include <stdint.h>



typedef void (*EngineUpdateCallback)(void);
typedef void (*EngineModalCallback)(void*);



// Sub-struct for modal and update callbacks
typedef struct EngineModalState
{
    EngineUpdateCallback pre_update_callback;
    EngineModalCallback callback;
    void* userdata;
    bool is_active;
    bool update_performed;
} EngineModalState;



// Sub-struct for the render thread worker
typedef struct RenderWorkerState
{
    RenderFrameQueue frame_queue;
    Renderer* backend_renderer; // Owned single-threaded backend when engine->renderer is wrapped by the runtime proxy
    uint64_t frame_counter;
    uint64_t last_applied_frame;
    RenderStats latest_stats;
    PlatformThread* thread;
    PlatformMutex* start_mutex;
    PlatformCondition* start_condition;
    bool is_ready;
    bool has_failed;
} RenderWorkerState;



// Describes an application that hosts the engine. The host owns the window, events, and graphics context
typedef struct EngineHostDesc
{
    GraphicsAPI api;
    Render_LoadProcFn load_proc;    // Loads functions from the host's current context
    uint32_t width;                 // Initial viewport size in pixels
    uint32_t height;
    uint32_t target_fps;            // 0 lets the host pace frames
    bool use_internal_ui;           // False when the host drives its own Dear ImGui
    const char* engine_assets_root; // Directory containing assets/shaders. NULL uses the working directory. Copied on init
    void (*set_mouse_capture)(bool captured, void* user_data); // Optional. Called when scripts capture or release the mouse
    void* user_data;
} EngineHostDesc;



// A camera that replaces the scene's cameras when rendering, without needing an entity
typedef struct EngineCameraOverride
{
    Vector3 position;
    Quaternion rotation;
    float fov;              // Vertical field of view in degrees
    float near_z;
    float far_z;
    uint32_t culling_masks; // Layer masks to draw
} EngineCameraOverride;



// Sub-struct for hosted mode. A hosted engine has no window and renders synchronously into output_target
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



// Struct for an "engine"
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



// Struct to sort cameras before rendering
typedef struct ActiveCamera
{
    uint32_t entity_id;
    int render_order;
} ActiveCamera;





// ----- Core functions (engine_core.c) -----

// Initializes Platform, Core, and Render systems
bool Engine_Init(PrismEngine* engine, const char* window_title, uint32_t window_width, uint32_t window_height, uint32_t target_fps, GraphicsAPI api);

// Shuts down all systems. Safe to call on a partially initialized engine
void Engine_Shutdown(PrismEngine* engine);

// Sets the active scene pointer
void Engine_SetActiveScene(PrismEngine* engine, Scene* active_scene);





// ----- Loop functions (engine_loop.c) -----

// Routes one event to the UI, input, and window state. Hosted applications push their events through this
void Engine_ProcessEvent(PrismEngine* engine, Event* e);

// Allows API to set custom runtime logic
void Engine_SetPreUpdateCallback(PrismEngine* engine, EngineUpdateCallback callback);

// Sets a custom function for the modal loop
void Engine_SetModalCallback(PrismEngine* engine, EngineModalCallback callback, void* userdata);

// Toggles physics and script updates
void Engine_SetSimulationMode(PrismEngine* engine, bool is_simulating);

// Updates the engines state
void Engine_Update(PrismEngine* engine);

// Renders everything in a scene including overlays and UI
void Engine_Render(PrismEngine* engine);

// Starts the main engine loop
void Engine_Run(PrismEngine* engine);





// ----- Hosted functions (engine_host.c) -----

// Initializes Core and Render systems on the host's current graphics context without creating a window
bool Engine_InitHosted(PrismEngine* engine, const EngineHostDesc* desc);

// Sets the hosted viewport size in pixels. Ignored when not hosted or when either dimension is 0
void Engine_SetViewportSize(PrismEngine* engine, uint32_t width, uint32_t height);

// Returns the backend-native texture the hosted engine renders into (a GLuint for OpenGL), or 0
uintptr_t Engine_GetOutputTexture(PrismEngine* engine);

// Renders from the given camera instead of the scene's cameras. NULL goes back to the scene's cameras. Ignored when not hosted
void Engine_SetCameraOverride(PrismEngine* engine, const EngineCameraOverride* camera);





// ----- Rendering functions -----

// Gathers all the lights in a scene and puts them into a lighting packet.
void Engine_GatherSceneLights(PrismEngine* engine, Scene* scene, RenderLighting* lighting, DirectionalLightData* dir_lights, uint32_t max_dir, PointLightData* point_lights, uint32_t max_point, SpotLightData* spot_lights, uint32_t max_spot);

// Gathers all the reflection probes in a scene and puts them into a lighting packet.
void Engine_GatherReflectionProbes(PrismEngine* engine, Scene* scene, RenderLighting* lighting, ReflectionProbeData* probes, uint32_t max_probes);

// Applies capture results from a completed render frame back into the scene.
void Engine_ApplyFrameResults(PrismEngine* engine, Scene* scene, const RenderFrameResult* result);

// Applies capture results from the last DrawWorld back into the scene.
void Engine_ApplyReflectionProbeResults(PrismEngine* engine, Scene* scene);

// Gathers all the cameras in a scene and sorts them
uint32_t Engine_GatherAndSortCameras(PrismEngine* engine, Scene* scene, ActiveCamera* active_cameras);

// Extracts visible scene geometry into the given RenderFrame (up to max_items). Spatial culling is done by the renderer.
uint32_t Engine_GatherVisibleGeometry(PrismEngine* engine, Scene* scene, Vector3 cam_pos, uint32_t culling_masks, RenderFrame* frame, uint32_t max_items);

// Builds an immutable render snapshot from the current scene state.
void Engine_BuildRenderFrame(PrismEngine* engine, Scene* scene, RenderFrame* frame);

// Main function to render a scene
void Engine_RenderScene(PrismEngine* engine);





// ----- Utility functions -----

// Get the main window pointer
Window* Engine_GetMainWindow(PrismEngine* engine);

// Get the main renderer pointer
Renderer* Engine_GetRenderer(PrismEngine* engine);

// Get the asset manager pointer
AssetManager* Engine_GetAssetManager(PrismEngine* engine);

// Copies counters and asynchronously resolved GPU timings from the latest completed frame.
RenderStats Engine_GetRenderStats(PrismEngine* engine);

// Captures the mouse to the window
void Engine_CaptureMouse(PrismEngine* engine);

// Releases the mouse to the OS
void Engine_ReleaseMouse(PrismEngine* engine);

// Returns if the mouse is currently captured by the engine
bool Engine_IsMouseCaptured(PrismEngine* engine);

// Set the target FPS of the engine
void Engine_SetTargetFPS(PrismEngine* engine, uint32_t fps);

// Returns the current target FPS
uint32_t Engine_GetTargetFPS(PrismEngine* engine);

// Returns the size the engine renders at: the viewport size when hosted, otherwise the window size
void Engine_GetOutputSize(PrismEngine* engine, uint32_t* width, uint32_t* height);





#endif // ENGINE_RUNTIME_H