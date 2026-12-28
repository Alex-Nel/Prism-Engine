#include "render.h"

#include <stdarg.h>
#include <stdio.h>



// Forward declerations of backend specific initialization functions
extern Renderer* Headless_Init();
extern Renderer* OpenGL_Init(const RenderInitDesc* desc);
// extern Renderer* Vulkan_Init(const RenderInitDesc* desc);
// extern Renderer* DirectX_Init(const RenderInitDesc* desc);
// extern Renderer* SoftwareRenderer_Init(const RenderInitDesc* desc);





// Formats and forwards a log message to an optional renderer log callback
void Render_LogMessage(Render_LogFn fn, void* user_data, RenderLogLevel level, const char* format, ...)
{
    if (!fn || !format)
        return;

    char buffer[2048];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);

    fn(user_data, level, buffer);
}





// Initializes the backend depending on the API chosen
Renderer* Render_Init(const RenderInitDesc* desc)
{
    if (!desc)
        return NULL;

    switch (desc->api)
    {
        case GRAPHICS_API_OPENGL:
            // Render_LogMessage(desc->log_fn, desc->log_user_data, RENDER_LOG_INFO, "Initializing OpenGL...");
            return OpenGL_Init(desc);
        case GRAPHICS_API_VULKAN:
            Render_LogMessage(desc->log_fn, desc->log_user_data, RENDER_LOG_INFO, "Vulkan not implemented yet");
            return NULL;
        case GRAPHICS_API_DIRECTX:
            Render_LogMessage(desc->log_fn, desc->log_user_data, RENDER_LOG_INFO, "DirectX not implemented yet");
            return NULL;
        case GRAPHICS_API_NONE:
            // Render_LogMessage(desc->log_fn, desc->log_user_data, RENDER_LOG_INFO, "Initializing Headless mode...");
            return Headless_Init();
        default:
            Render_LogMessage(desc->log_fn, desc->log_user_data, RENDER_LOG_INFO, "Default renderer not implemented yet");
            return NULL;
    }
}