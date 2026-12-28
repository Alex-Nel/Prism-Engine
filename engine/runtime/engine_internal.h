#ifndef ENGINE_INTERNAL_H
#define ENGINE_INTERNAL_H



#include "engine_runtime.h"



// Shared between the engine runtime files. Not part of the runtime API

// Initializes every system that runs after the renderer exists. Shuts the engine down on failure (engine_core.c)
bool Engine_InitSystems(PrismEngine* engine, bool init_ui, bool start_render_thread);

// Advances and submits the engine while a native move or resize loop blocks Engine_Run (engine_loop.c)
void Engine_OnModalEvent(Window* window, void* userdata);

// Records a hosted mouse capture change and lets the host apply it to its own window (engine_host.c)
void Engine_SetHostMouseCapture(PrismEngine* engine, bool captured);

// Forwards renderer log callbacks into core logging (engine_core.c)
void Engine_RenderLogCallback(void* user_data, RenderLogLevel level, const char* message);



// Function pointer for waking up a render proxy
typedef void (*EngineRenderProxyWakeFunction)(void* user_data);

// Internal helpers shared between engine_render_proxy.c and engine_render_thread.c
void EngineRenderProxy_SetWake(Renderer* proxy, EngineRenderProxyWakeFunction wake, void* wake_user_data);
void EngineRenderProxy_SetOwner(Renderer* proxy, uint64_t thread_id);
bool EngineRenderProxy_ProcessPending(Renderer* proxy);
void EngineRenderProxy_SignalStopping(Renderer* proxy);
void EngineRenderProxy_Destroy(Renderer* proxy);



#endif // ENGINE_INTERNAL_H