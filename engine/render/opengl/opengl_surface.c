#include "opengl_surface.h"
#include <string.h>










// Initializes the OpenGL surface using the caller-provided platform hooks
bool RenderGLSurface_Init(RenderGLSurface* surface, void* native_window, const RenderGLSurfaceOps* ops)
{
    if (!surface || !native_window || !ops)
        return false;

    if (!ops->create_context || !ops->destroy_context || !ops->make_current || !ops->swap_buffers || !ops->get_proc_address)
        return false;
    
    void* context = ops->create_context(native_window);
    if (!context)
        return false;
    
    if (!ops->make_current(native_window, context))
    {
        ops->destroy_context(context);
        return false;
    }
    
    surface->native_window = native_window;
    surface->gl_context = context;
    surface->ops = *ops;

    return true;
}










// Shuts down the OpenGL context
void RenderGLSurface_Shutdown(RenderGLSurface* surface)
{
    if (!surface)
        return;

    if (surface->native_window && surface->gl_context)
    {
        if (surface->ops.make_current)
            surface->ops.make_current(surface->native_window, NULL);
        if (surface->ops.destroy_context)
            surface->ops.destroy_context(surface->gl_context);
    }
    
    memset(surface, 0, sizeof(*surface));
}










// Makes a specific OpenGL surface current for the window
bool RenderGLSurface_MakeCurrent(RenderGLSurface* surface)
{
    if (!surface || !surface->native_window || !surface->gl_context || !surface->ops.make_current)
        return false;

    return surface->ops.make_current(surface->native_window, surface->gl_context);
}










// Releases the current OpenGL context
void RenderGLSurface_ReleaseCurrent(RenderGLSurface* surface)
{
    if (!surface || !surface->ops.release_current)
        return;

    surface->ops.release_current();
}










// Presents the OpenGL surface to the current window
void RenderGLSurface_Present(RenderGLSurface* surface)
{
    if (!surface || !surface->native_window || !surface->ops.swap_buffers)
        return;

    surface->ops.swap_buffers(surface->native_window);
}










// Enables/Disables VSync for an OpenGL surface
void RenderGLSurface_SetVSync(RenderGLSurface* surface, bool enabled)
{
    if (!surface || !surface->ops.set_swap_interval)
        return;
    
    surface->ops.set_swap_interval(enabled ? 1 : 0);
}