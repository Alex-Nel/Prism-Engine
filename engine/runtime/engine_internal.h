#ifndef ENGINE_INTERNAL_H
#define ENGINE_INTERNAL_H



#include "engine_runtime.h"



// --- Shared between the engine runtime files. Not part of the runtime API ---

/// Initializes subsystems that run after renderer creation, shutting down `engine` on failure (`engine_core.c`).
/// @param start_render_thread If true, wraps the backend in a proxy and launches the render worker thread.
bool Engine_InitSystems(PrismEngine* engine, bool init_ui, bool start_render_thread);

/// Advances and submits a frame non-blockingly while a native move/resize loop blocks `Engine_Run` (`engine_loop.c`).
void Engine_OnModalEvent(Window* window, void* userdata);

/// Records hosted mouse capture state and invokes the host callback if registered (`engine_host.c`; no-op if `engine` is NULL).
void Engine_SetHostMouseCapture(PrismEngine* engine, bool captured);

/// Forwards renderer log callbacks into core logging (`engine_core.c`).
void Engine_RenderLogCallback(void* user_data, RenderLogLevel level, const char* message);



/// Callback invoked to wake the render worker when a synchronous proxy command is queued.
typedef void (*EngineRenderProxyWakeFunction)(void* user_data);

/// Registers the wake callback invoked when a caller queues a command on `proxy`.
void EngineRenderProxy_SetWake(Renderer* proxy, EngineRenderProxyWakeFunction wake, void* wake_user_data);

/// Assigns the thread ID allowed to invoke the underlying backend directly without marshaling.
void EngineRenderProxy_SetOwner(Renderer* proxy, uint64_t thread_id);

/// Executes one pending forwarded command directly on the backend (returns false if none pending).
bool EngineRenderProxy_ProcessPending(Renderer* proxy);

/// Marks `proxy` as stopping, wakes blocked callers, and waits until all active callers exit.
void EngineRenderProxy_SignalStopping(Renderer* proxy);

/// Signals stop, destroys synchronization primitives, and frees `proxy` (call after worker joins).
void EngineRenderProxy_Destroy(Renderer* proxy);



#endif // ENGINE_INTERNAL_H