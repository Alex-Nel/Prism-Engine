#ifndef OPENGL_SURFACE_H
#define OPENGL_SURFACE_H



#include "render/render.h"
#include <stdbool.h>



// Renderer-owned OpenGL context + window bound to caller supplied surface hooks
typedef struct RenderGLSurface
{
    void* native_window;
    void* gl_context;
    RenderGLSurfaceOps ops;
} RenderGLSurface;





// Initializes the OpenGL surface using the provided platform hooks
bool RenderGLSurface_Init(RenderGLSurface* surface, void* native_window, const RenderGLSurfaceOps* ops);

// Shuts down the OpenGL context
void RenderGLSurface_Shutdown(RenderGLSurface* surface);

// Makes a specific OpenGL surface current for the window
bool RenderGLSurface_MakeCurrent(RenderGLSurface* surface);

// Releases the current OpenGL context
void RenderGLSurface_ReleaseCurrent(RenderGLSurface* surface);

// Presents the OpenGL surface to the current window
void RenderGLSurface_Present(RenderGLSurface* surface);

// Enables/Disables VSync for an OpenGL surface
void RenderGLSurface_SetVSync(RenderGLSurface* surface, bool enabled);





#endif // OPENGL_SURFACE_H