#ifndef PLATFORM_H
#define PLATFORM_H

#include <stdbool.h>
#include <stdint.h>

#include "core/event_core.h"
#include "core/input_core.h"
#include "core/log_core.h"
#include "core/time_core.h"
#include "core/graphics_core.h"


/// Opaque platform window handle.
typedef struct Window Window;

/// Opaque mutex synchronization primitive.
typedef struct PlatformMutex PlatformMutex;

/// Opaque condition variable primitive.
typedef struct PlatformCondition PlatformCondition;

/// Opaque joinable thread handle.
typedef struct PlatformThread PlatformThread;

/// Entry point for a platform thread; its return value is reported by `Platform_JoinThread`.
typedef int (*PlatformThreadFunction)(void* user_data);

/// Per-window callback invoked synchronously during native modal move/resize loops on the main thread.
typedef void (*PlatformEventWatchCallback)(Window* window, void* user_data);





// ----- Functions for initializing and shuting down platform -----

/// Sets an OpenGL context or framebuffer hint before calling `Platform_Init`.
/// @note On SDL, selecting `GRAPHICS_GL_PROFILE_CORE` also sets `SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG`.
void Platform_SetGLAttribute(GraphicsGLAttribute attr, int value);

/// Initializes the platform backend and creates a window for the requested graphics API.
/// @param title Window title; NULL defaults to `"Prism Engine"`.
/// @return Owned window handle (release with `Platform_Shutdown`), or NULL on failure or `GRAPHICS_API_NONE` (headless mode).
/// @note In headless mode, SDL still initializes `SDL_INIT_EVENTS` and should be paired with `Platform_Shutdown(NULL)`.
Window* Platform_Init(const char* title, uint32_t width, uint32_t height, GraphicsAPI api);

/// Closes and frees `window`, shutting down global backend state once no windows remain (safe with NULL).
void Platform_Shutdown(Window* window);

/// Returns the underlying backend window handle (`SDL_Window*` or `RGFW_window*`), or NULL.
void* Platform_GetNativeWindow(Window* window);

/// Returns the platform-independent ID assigned to `window`, or 0 if NULL.
uint32_t Platform_GetWindowID(Window* window);

/// Writes `window`'s top-left screen coordinates into non-NULL `x`/`y` pointers (no-op if `window` is NULL).
void Platform_GetWindowPosition(Window* window, int* x, int* y);

/// Returns the cached width of `window` in pixels, or 0 if NULL.
uint32_t Platform_GetWindowWidth(Window* window);

/// Returns the cached height of `window` in pixels, or 0 if NULL.
uint32_t Platform_GetWindowHeight(Window* window);

/// Updates `window`'s cached width and height (does not resize the underlying OS window).
void Platform_SetWindowSize(Window* window, uint32_t width, uint32_t height);

/// Minimizes or restores `window` when the cached minimized state differs (no-op if NULL).
void Platform_SetWindowMinimized(Window* window, bool minimized);

/// Returns the cached minimized state of `window` (false if NULL).
/// @note Updated by `Platform_SetWindowMinimized` and polled minimize/restore events.
bool Platform_IsWindowMinimized(Window* window);

/// Sets the window icon from raw 3-channel RGB or 4-channel RGBA pixel data.
/// @return false on invalid arguments, unsupported channel count, or backend failure.
bool Platform_SetWindowIcon(Window* window, const void* pixels, uint32_t width, uint32_t height, uint32_t channels);





// ----- Platform utility functions -----

/// Registers or clears (`callback == NULL`) a modal-loop event callback for `window` (no-op if `window` is NULL).
void Platform_SetEventWatchCallback(Window* window, PlatformEventWatchCallback callback, void* user_data);

/// Polls the next relevant platform event and translates it into `*e`.
/// @return true if an event was written to `e`, false if the queue is empty or `e` is NULL.
bool Platform_PollEvents(Event* e);

/// Returns high-resolution monotonic time in seconds.
double Platform_GetTime();

/// Sleeps the calling thread for the given number of milliseconds.
void Platform_Delay(uint32_t ms);

/// Raises `window` to the foreground; returns false if NULL or on backend failure.
bool Platform_RaiseWindow(Window* window);

/// Returns whether relative mouse capture is enabled on `window` (false if NULL).
bool Platform_IsMouseCaptured(Window* window);

/// Enables or disables relative mouse mode (cursor hidden/captured with relative deltas).
void Platform_SetRelativeMouseMode(Window* window, bool enabled);

/// Warps the cursor to the center of `window` based on its cached width and height.
void Platform_WarpMouseToMiddle(Window* window);

/// Enables text input events for `window`.
void Platform_StartTextInput(Window* window);

/// Disables text input events for `window`.
void Platform_StopTextInput(Window* window);

/// Returns whether `window` is currently accepting text input (false if NULL).
bool Platform_IsTextInputActive(Window* window);

/// Copies UTF-8 `text` to the system clipboard (returns false if NULL or on backend failure).
bool Platform_SetClipboardText(const char* text);

/// Returns backend-allocated UTF-8 text from the system clipboard, or NULL.
/// @return Owned string that must be released with `Platform_FreeClipboardText`.
char* Platform_GetClipboardText();

/// Releases a string previously returned by `Platform_GetClipboardText`.
void Platform_FreeClipboardText(char* text);





// ----- OpenGL specific platform functions -----

/// Creates (or retrieves, on RGFW) an OpenGL context for `native_window`, or NULL on failure.
void* Platform_GL_CreateContext(void* native_window);

/// Destroys an OpenGL context created by `Platform_GL_CreateContext` (no-op if NULL).
void Platform_GL_DestroyContext(void* context);

/// Makes `context` current for `native_window` on the calling thread.
/// @note On RGFW, passing NULL for either argument releases the current context and returns true.
bool Platform_GL_MakeCurrent(void* native_window, void* context);

/// Detaches the current OpenGL context from the calling thread.
void Platform_GL_ReleaseCurrent(void);

/// Swaps the front and back OpenGL buffers of `native_window` (no-op if NULL).
void Platform_GL_SwapBuffers(void* native_window);

/// Sets the OpenGL swap interval (VSync). On RGFW, falls back to the first open window if none is current.
void Platform_GL_SetSwapInterval(int interval);

/// Resolves an OpenGL function pointer by name, or NULL if unavailable.
void* Platform_GL_GetProcAddress(const char* name);





// ----- Synchronization -----

/// Allocates and initializes a non-recursive mutex, or NULL on failure.
PlatformMutex* Platform_CreateMutex();

/// Destroys and frees `mutex` (no-op if NULL).
void Platform_DestroyMutex(PlatformMutex* mutex);

/// Locks `mutex` (no-op if NULL).
void Platform_LockMutex(PlatformMutex* mutex);

/// Unlocks `mutex` (no-op if NULL).
void Platform_UnlockMutex(PlatformMutex* mutex);


/// Allocates and initializes a condition variable, or NULL on failure.
PlatformCondition* Platform_CreateCondition();

/// Destroys and frees `condition` (no-op if NULL).
void Platform_DestroyCondition(PlatformCondition* condition);

/// Wakes one thread waiting on `condition` (no-op if NULL).
void Platform_SignalCondition(PlatformCondition* condition);

/// Wakes all threads waiting on `condition` (no-op if NULL).
void Platform_BroadcastCondition(PlatformCondition* condition);

/// Atomically unlocks `mutex` and waits until `condition` is signaled (no-op if either is NULL).
void Platform_WaitCondition(PlatformCondition* condition, PlatformMutex* mutex);

/// Waits on `condition` up to `timeout_ms` milliseconds.
/// @return true if signaled before timeout, false on timeout or NULL arguments.
/// @note SDL casts `timeout_ms` to `Sint32`; RGFW compares against wall-clock `TIME_UTC`.
bool Platform_WaitConditionTimeout(PlatformCondition* condition, PlatformMutex* mutex, uint32_t timeout_ms);





// ----- Threads -----

/// Creates and starts a joinable thread running `function(user_data)`, or NULL on failure or NULL `function`.
/// @param name Optional thread name (defaults to `"PrismThread"` on SDL; ignored on RGFW).
PlatformThread* Platform_CreateThread(PlatformThreadFunction function, const char* name, void* user_data);

/// Waits for `thread` to finish, optionally writes its exit code to `result`, and frees `thread` (no-op if NULL).
void Platform_JoinThread(PlatformThread* thread, int* result);

/// Returns a stable unique identifier for the calling thread.
uint64_t Platform_GetCurrentThreadID();





#endif // PLATFORM_H