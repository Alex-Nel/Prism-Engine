#ifndef OPENGL_SURFACE_H
#define OPENGL_SURFACE_H



#include "render/render.h"
#include <stdbool.h>



/// Renderer-owned OpenGL context and native window bound to caller-supplied surface hooks.
typedef struct RenderGLSurface
{
    void* native_window;
    void* gl_context;
    RenderGLSurfaceOps ops;
} RenderGLSurface;





/// Creates an OpenGL context using `ops` and makes it current for `native_window`.
/// @pre `create_context`, `destroy_context`, `make_current`, `swap_buffers`, and `get_proc_address` must be non-NULL (`release_current` and `set_swap_interval` are optional).
/// @return false if any required hook or argument is NULL, context creation fails, or making current fails.
bool RenderGLSurface_Init(RenderGLSurface* surface, void* native_window, const RenderGLSurfaceOps* ops);

/// Detaches and destroys the owned OpenGL context, then zeroes `surface` (no-op if NULL).
void RenderGLSurface_Shutdown(RenderGLSurface* surface);

/// Makes `surface`'s OpenGL context current on the calling thread (false if NULL or hook fails).
bool RenderGLSurface_MakeCurrent(RenderGLSurface* surface);

/// Detaches the current OpenGL context via `ops.release_current` (no-op if NULL or hook omitted).
void RenderGLSurface_ReleaseCurrent(RenderGLSurface* surface);

/// Swaps the front and back buffers for `surface` (no-op if NULL or uninitialized).
void RenderGLSurface_Present(RenderGLSurface* surface);

/// Sets swap interval to `1` when enabled or `0` when disabled (no-op if NULL or hook omitted).
void RenderGLSurface_SetVSync(RenderGLSurface* surface, bool enabled);





#endif // OPENGL_SURFACE_H