#ifndef ENGINE_RENDER_THREAD_H
#define ENGINE_RENDER_THREAD_H


#include "render/render_frame.h"
#include "platform/platform_core.h"






/// Ownership state for one slot in the bounded two-slot render frame queue.
typedef enum RenderFrameSlotState
{
    RENDER_FRAME_SLOT_FREE = 0,
    RENDER_FRAME_SLOT_WRITING,
    RENDER_FRAME_SLOT_READY,
    RENDER_FRAME_SLOT_RENDERING,
    RENDER_FRAME_SLOT_COMPLETE,
    RENDER_FRAME_SLOT_APPLYING
} RenderFrameSlotState;





/// Synchronized two-slot frame handoff between update and render threads.
typedef struct RenderFrameQueue
{
    RenderFrame buffers[2];
    RenderFrameResult results[2];
    RenderFrameSlotState slot_states[2];
    uint32_t write_index;
    void* scene_identities[2];
    bool stopping;
    bool wake_requested;
    bool redraw_requested;
    uint32_t redraw_width;
    uint32_t redraw_height;
    PlatformMutex* mutex;
    PlatformCondition* frame_ready;
    PlatformCondition* slot_changed;
} RenderFrameQueue;





/// Initializes a bounded two-slot render frame queue (cleans up and returns false on failure).
bool RenderFrameQueue_Init(RenderFrameQueue* queue);

/// Signals stop, frees both frame buffers, and destroys synchronization primitives (call after worker joins).
void RenderFrameQueue_Shutdown(RenderFrameQueue* queue);



/// Claims a free frame slot for writing, blocking until one is available or stop is requested (returns NULL if stopping).
RenderFrame* RenderFrameQueue_BeginWrite(RenderFrameQueue* queue);

/// Publishes the currently held write slot as ready, associates `scene_identity`, and wakes the render thread.
bool RenderFrameQueue_CommitWrite(RenderFrameQueue* queue, void* scene_identity);

/// Blocks until a ready frame, modal redraw, wake, or stop occurs.
/// Prefers newly submitted frames over redraws; orders simultaneous ready frames by ascending `frame_id`.
/// @return true if a frame slot was claimed for rendering, false on wake-only or stop.
bool RenderFrameQueue_WaitRead(RenderFrameQueue* queue, uint32_t* slot_index, const RenderFrame** frame, bool* is_redraw, uint32_t* output_width, uint32_t* output_height);

/// Publishes `result` for a rendering slot, marks it complete, and wakes waiting threads.
void RenderFrameQueue_CompleteRead(RenderFrameQueue* queue, uint32_t slot_index, const RenderFrameResult* result);

/// Claims the oldest completed slot for main-thread application (optionally blocking until one completes or stop occurs).
bool RenderFrameQueue_AcquireCompleted(RenderFrameQueue* queue, bool wait, uint32_t* slot_index, const RenderFrameResult** result);

/// Clears `scene_identity` and returns an applying slot to the free state.
void RenderFrameQueue_ReleaseCompleted(RenderFrameQueue* queue, uint32_t slot_index);

/// Returns whether at least one slot is currently free (false if NULL or uninitialized).
bool RenderFrameQueue_HasFreeSlot(RenderFrameQueue* queue);

/// Returns whether shutdown has been requested (true if NULL or uninitialized).
bool RenderFrameQueue_IsStopping(RenderFrameQueue* queue);

/// Wakes the consumer thread to process non-frame renderer commands.
void RenderFrameQueue_Wake(RenderFrameQueue* queue);

/// Requests replay of the newest completed frame at `(width, height)` (no-op if either dimension is 0).
void RenderFrameQueue_RequestRedraw(RenderFrameQueue* queue, uint32_t width, uint32_t height);

/// Marks the queue stopping, cancels redraws, and broadcasts to all waiting threads.
void RenderFrameQueue_RequestStop(RenderFrameQueue* queue);



struct PrismEngine;

/// Wraps `engine->renderer` in a thread-forwarding proxy before systems cache the pointer (idempotent).
bool EngineRenderThread_WrapRenderer(struct PrismEngine* engine);

/// Wraps the renderer, releases the context from the calling thread, starts the render worker, and waits until ready.
bool EngineRenderThread_Start(struct PrismEngine* engine);

/// Stops and joins the render worker, tears down the backend and proxy, and destroys worker sync primitives.
void EngineRenderThread_Stop(struct PrismEngine* engine);

/// Acquires one completed result (optionally blocking), applies it if matching `active_scene`, and frees its slot.
bool EngineRenderThread_ApplyOneCompletion(struct PrismEngine* engine, bool wait);

/// Applies every currently available completed render result without blocking.
void EngineRenderThread_PumpCompletions(struct PrismEngine* engine);

/// Executes the just-committed frame synchronously on the calling thread (used in hosted mode).
bool EngineRenderThread_RenderInline(struct PrismEngine* engine);





#endif // ENGINE_RENDER_THREAD_H