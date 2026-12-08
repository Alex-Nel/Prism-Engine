#include "ui_core.h"
#include "log_core.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CIMGUI_DEFINE_ENUMS_AND_STRUCTS
#include "cimgui/cimgui.h"



// ImGui vertices are copied straight into the overlay draw list
_Static_assert(sizeof(ImDrawVert) == sizeof(OverlayVertex), "ImDrawVert must match OverlayVertex");
_Static_assert(offsetof(ImDrawVert, pos) == offsetof(OverlayVertex, position), "ImDrawVert must match OverlayVertex");
_Static_assert(offsetof(ImDrawVert, uv) == offsetof(OverlayVertex, uv), "ImDrawVert must match OverlayVertex");
_Static_assert(offsetof(ImDrawVert, col) == offsetof(OverlayVertex, color), "ImDrawVert must match OverlayVertex");
_Static_assert(sizeof(ImDrawIdx) == sizeof(uint16_t), "Overlay indices are 16-bit");



#define UI_LAYOUT_STACK_SIZE 16
#define UI_MAX_CLOSABLE_WINDOWS 32
#define UI_MAX_COLOR_TARGETS 4



// Indices match Prism::UIElement
enum
{
    UI_COLOR_TEXT,
    UI_COLOR_WINDOW,
    UI_COLOR_HEADER,
    UI_COLOR_BORDER,
    UI_COLOR_BUTTON,
    UI_COLOR_BUTTON_HOVER,
    UI_COLOR_BUTTON_ACTIVE,
    UI_COLOR_TOGGLE,
    UI_COLOR_TOGGLE_HOVER,
    UI_COLOR_TOGGLE_CURSOR,
    UI_COLOR_SELECT,
    UI_COLOR_SELECT_ACTIVE,
    UI_COLOR_SLIDER,
    UI_COLOR_SLIDER_CURSOR,
    UI_COLOR_SLIDER_CURSOR_HOVER,
    UI_COLOR_SLIDER_CURSOR_ACTIVE,
    UI_COLOR_PROPERTY,
    UI_COLOR_EDIT,
    UI_COLOR_EDIT_CURSOR,
    UI_COLOR_COMBO,
    UI_COLOR_CHART,
    UI_COLOR_CHART_COLOR,
    UI_COLOR_CHART_COLOR_HIGHLIGHT,
    UI_COLOR_SCROLLBAR,
    UI_COLOR_SCROLLBAR_CURSOR,
    UI_COLOR_SCROLLBAR_CURSOR_HOVER,
    UI_COLOR_SCROLLBAR_CURSOR_ACTIVE,
    UI_COLOR_TAB_HEADER,
    UI_COLOR_COUNT
};





// ImGui style colors driven by each UI element color. Each list ends at -1.
static const int element_color_targets[UI_COLOR_COUNT][UI_MAX_COLOR_TARGETS] = {
    [UI_COLOR_TEXT]                    = { ImGuiCol_Text, -1 },
    [UI_COLOR_WINDOW]                  = { ImGuiCol_WindowBg, ImGuiCol_PopupBg, -1 },
    [UI_COLOR_HEADER]                  = { ImGuiCol_TitleBg, ImGuiCol_TitleBgActive, ImGuiCol_TitleBgCollapsed, ImGuiCol_MenuBarBg },
    [UI_COLOR_BORDER]                  = { ImGuiCol_Border, ImGuiCol_Separator, -1 },
    [UI_COLOR_BUTTON]                  = { ImGuiCol_Button, -1 },
    [UI_COLOR_BUTTON_HOVER]            = { ImGuiCol_ButtonHovered, ImGuiCol_HeaderHovered, -1 },
    [UI_COLOR_BUTTON_ACTIVE]           = { ImGuiCol_ButtonActive, ImGuiCol_HeaderActive, -1 },
    [UI_COLOR_TOGGLE]                  = { ImGuiCol_FrameBg, -1 },
    [UI_COLOR_TOGGLE_HOVER]            = { ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive, -1 },
    [UI_COLOR_TOGGLE_CURSOR]           = { ImGuiCol_CheckMark, -1 },
    [UI_COLOR_SELECT]                  = { -1 },
    [UI_COLOR_SELECT_ACTIVE]           = { ImGuiCol_Header, -1 },
    [UI_COLOR_SLIDER]                  = { ImGuiCol_FrameBg, -1 },
    [UI_COLOR_SLIDER_CURSOR]           = { ImGuiCol_SliderGrab, -1 },
    [UI_COLOR_SLIDER_CURSOR_HOVER]     = { -1 },
    [UI_COLOR_SLIDER_CURSOR_ACTIVE]    = { ImGuiCol_SliderGrabActive, -1 },
    [UI_COLOR_PROPERTY]                = { ImGuiCol_FrameBg, -1 },
    [UI_COLOR_EDIT]                    = { ImGuiCol_FrameBg, -1 },
    [UI_COLOR_EDIT_CURSOR]             = { ImGuiCol_InputTextCursor, -1 },
    [UI_COLOR_COMBO]                   = { ImGuiCol_FrameBg, -1 },
    [UI_COLOR_CHART]                   = { ImGuiCol_FrameBg, -1 },
    [UI_COLOR_CHART_COLOR]             = { ImGuiCol_PlotLines, ImGuiCol_PlotHistogram, -1 },
    [UI_COLOR_CHART_COLOR_HIGHLIGHT]   = { ImGuiCol_PlotLinesHovered, ImGuiCol_PlotHistogramHovered, -1 },
    [UI_COLOR_SCROLLBAR]               = { ImGuiCol_ScrollbarBg, -1 },
    [UI_COLOR_SCROLLBAR_CURSOR]        = { ImGuiCol_ScrollbarGrab, -1 },
    [UI_COLOR_SCROLLBAR_CURSOR_HOVER]  = { ImGuiCol_ScrollbarGrabHovered, -1 },
    [UI_COLOR_SCROLLBAR_CURSOR_ACTIVE] = { ImGuiCol_ScrollbarGrabActive, -1 },
    [UI_COLOR_TAB_HEADER]              = { ImGuiCol_Tab, ImGuiCol_TableHeaderBg, -1 },
};





static const uint8_t theme_red[UI_COLOR_COUNT][4] = {
    [UI_COLOR_TEXT]                    = { 190, 190, 190, 255 },
    [UI_COLOR_WINDOW]                  = {  30,  33,  40, 215 },
    [UI_COLOR_HEADER]                  = { 181,  45,  69, 220 },
    [UI_COLOR_BORDER]                  = {  51,  55,  67, 255 },
    [UI_COLOR_BUTTON]                  = { 181,  45,  69, 255 },
    [UI_COLOR_BUTTON_HOVER]            = { 190,  50,  70, 255 },
    [UI_COLOR_BUTTON_ACTIVE]           = { 195,  55,  75, 255 },
    [UI_COLOR_TOGGLE]                  = {  51,  55,  67, 255 },
    [UI_COLOR_TOGGLE_HOVER]            = {  45,  60,  60, 255 },
    [UI_COLOR_TOGGLE_CURSOR]           = { 181,  45,  69, 255 },
    [UI_COLOR_SELECT]                  = {  51,  55,  67, 255 },
    [UI_COLOR_SELECT_ACTIVE]           = { 181,  45,  69, 255 },
    [UI_COLOR_SLIDER]                  = {  51,  55,  67, 255 },
    [UI_COLOR_SLIDER_CURSOR]           = { 181,  45,  69, 255 },
    [UI_COLOR_SLIDER_CURSOR_HOVER]     = { 186,  50,  74, 255 },
    [UI_COLOR_SLIDER_CURSOR_ACTIVE]    = { 191,  55,  79, 255 },
    [UI_COLOR_PROPERTY]                = {  51,  55,  67, 255 },
    [UI_COLOR_EDIT]                    = {  51,  55,  67, 225 },
    [UI_COLOR_EDIT_CURSOR]             = { 190, 190, 190, 255 },
    [UI_COLOR_COMBO]                   = {  51,  55,  67, 255 },
    [UI_COLOR_CHART]                   = {  51,  55,  67, 255 },
    [UI_COLOR_CHART_COLOR]             = { 170,  40,  60, 255 },
    [UI_COLOR_CHART_COLOR_HIGHLIGHT]   = { 255,   0,   0, 255 },
    [UI_COLOR_SCROLLBAR]               = {  30,  33,  40, 255 },
    [UI_COLOR_SCROLLBAR_CURSOR]        = {  64,  84,  95, 255 },
    [UI_COLOR_SCROLLBAR_CURSOR_HOVER]  = {  70,  90, 100, 255 },
    [UI_COLOR_SCROLLBAR_CURSOR_ACTIVE] = {  75,  95, 105, 255 },
    [UI_COLOR_TAB_HEADER]              = { 181,  45,  69, 220 },
};





static const uint8_t theme_blue[UI_COLOR_COUNT][4] = {
    [UI_COLOR_TEXT]                    = {  20,  20,  20, 255 },
    [UI_COLOR_WINDOW]                  = { 202, 212, 214, 215 },
    [UI_COLOR_HEADER]                  = { 137, 182, 224, 220 },
    [UI_COLOR_BORDER]                  = { 140, 159, 173, 255 },
    [UI_COLOR_BUTTON]                  = { 137, 182, 224, 255 },
    [UI_COLOR_BUTTON_HOVER]            = { 142, 187, 229, 255 },
    [UI_COLOR_BUTTON_ACTIVE]           = { 147, 192, 234, 255 },
    [UI_COLOR_TOGGLE]                  = { 177, 210, 210, 255 },
    [UI_COLOR_TOGGLE_HOVER]            = { 170, 200, 200, 255 },
    [UI_COLOR_TOGGLE_CURSOR]           = { 137, 182, 224, 255 },
    [UI_COLOR_SELECT]                  = { 177, 210, 210, 255 },
    [UI_COLOR_SELECT_ACTIVE]           = { 137, 182, 224, 255 },
    [UI_COLOR_SLIDER]                  = { 177, 210, 210, 255 },
    [UI_COLOR_SLIDER_CURSOR]           = { 137, 182, 224, 245 },
    [UI_COLOR_SLIDER_CURSOR_HOVER]     = { 142, 188, 229, 255 },
    [UI_COLOR_SLIDER_CURSOR_ACTIVE]    = { 147, 193, 234, 255 },
    [UI_COLOR_PROPERTY]                = { 210, 210, 210, 255 },
    [UI_COLOR_EDIT]                    = { 210, 210, 210, 225 },
    [UI_COLOR_EDIT_CURSOR]             = {  20,  20,  20, 255 },
    [UI_COLOR_COMBO]                   = { 210, 210, 210, 255 },
    [UI_COLOR_CHART]                   = { 210, 210, 210, 255 },
    [UI_COLOR_CHART_COLOR]             = { 137, 182, 224, 255 },
    [UI_COLOR_CHART_COLOR_HIGHLIGHT]   = { 255,   0,   0, 255 },
    [UI_COLOR_SCROLLBAR]               = { 190, 200, 200, 255 },
    [UI_COLOR_SCROLLBAR_CURSOR]        = {  64,  84,  95, 255 },
    [UI_COLOR_SCROLLBAR_CURSOR_HOVER]  = {  70,  90, 100, 255 },
    [UI_COLOR_SCROLLBAR_CURSOR_ACTIVE] = {  75,  95, 105, 255 },
    [UI_COLOR_TAB_HEADER]              = { 137, 182, 224, 220 },
};










// Row layout state (rows of N equal or fixed-width columns) for the current window or group
typedef struct UILayout
{
    int cols;
    int index;
    float height;
    float item_width;   // Zero for dynamic rows
    float row_width;
    float row_start_x;
    bool window_hidden;
} UILayout;



typedef struct UIWindowOpenState
{
    ImGuiID id;
    bool open;
} UIWindowOpenState;





static ImGuiContext* ui_context;
static bool frame_open;

static UILayout layout_stack[UI_LAYOUT_STACK_SIZE];
static int layout_depth;

static char pending_tooltip[512];
static bool has_pending_tooltip;

static UIWindowOpenState window_open_states[UI_MAX_CLOSABLE_WINDOWS];
static int window_open_state_count;

static bool left_ctrl, right_ctrl, left_shift, right_shift, left_alt, right_alt;

static UIClipboardSetCallback clipboard_set_text;
static UIClipboardGetCallback clipboard_get_text;
static UIClipboardFreeCallback clipboard_free_text;
static char* clipboard_text;

static UITextureCreateCallback texture_create;
static UITextureDestroyCallback texture_destroy;
static void* texture_user_data;





// Returns system clipboard text to ImGui. ImGui does not free it, so it is kept until the next request.
static const char* UI_ClipboardGet(ImGuiContext* ctx)
{
    (void)ctx;

    if (!clipboard_get_text || !clipboard_free_text)
        return NULL;

    if (clipboard_text)
        clipboard_free_text(clipboard_text);

    clipboard_text = clipboard_get_text();
    return clipboard_text;
}





// Copies ImGui's selected text to the system clipboard
static void UI_ClipboardSet(ImGuiContext* ctx, const char* text)
{
    (void)ctx;

    if (clipboard_set_text && text)
        clipboard_set_text(text);
}





// Clears the per-frame and per-context state
static void UI_ResetState(void)
{
    frame_open = false;
    layout_depth = 0;
    has_pending_tooltip = false;
    window_open_state_count = 0;
    left_ctrl = right_ctrl = left_shift = right_shift = left_alt = right_alt = false;
}





// Initializes the ImGui context
bool UI_Init()
{
    if (ui_context)
        return true;

    ui_context = igCreateContext(NULL);
    if (!ui_context)
        return false;

    ImGuiIO* io = igGetIO_Nil();
    io->IniFilename = NULL;
    io->LogFilename = NULL;
    io->BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io->Fonts->TexDesiredFormat = ImTextureFormat_RGBA32;
    ImFontAtlas_AddFontDefaultBitmap(io->Fonts, NULL);

    ImGuiPlatformIO* platform_io = igGetPlatformIO_Nil();
    platform_io->Platform_GetClipboardTextFn = UI_ClipboardGet;
    platform_io->Platform_SetClipboardTextFn = UI_ClipboardSet;

    igStyleColorsDark(NULL);
    UI_ResetState();

    return true;
}





// Shuts down the UI system. GPU textures are owned by the renderer, which has already shut down.
void UI_Shutdown()
{
    if (ui_context)
        igDestroyContext(ui_context);
    ui_context = NULL;

    if (clipboard_text && clipboard_free_text)
        clipboard_free_text(clipboard_text);
    clipboard_text = NULL;

    UI_ResetState();
}





// Converts an engine keycode to an ImGui key
static ImGuiKey UI_TranslateKey(KeyCode key)
{
    if (key >= KEYCODE_A && key <= KEYCODE_Z)
        return (ImGuiKey)(ImGuiKey_A + (key - KEYCODE_A));
    if (key >= KEYCODE_0 && key <= KEYCODE_9)
        return (ImGuiKey)(ImGuiKey_0 + (key - KEYCODE_0));
    if (key >= KEYCODE_F1 && key <= KEYCODE_F12)
        return (ImGuiKey)(ImGuiKey_F1 + (key - KEYCODE_F1));

    switch (key)
    {
        case KEYCODE_ESCAPE:        return ImGuiKey_Escape;
        case KEYCODE_DELETE:        return ImGuiKey_Delete;
        case KEYCODE_GRAVE:         return ImGuiKey_GraveAccent;
        case KEYCODE_MINUS:         return ImGuiKey_Minus;
        case KEYCODE_EQUALS:        return ImGuiKey_Equal;
        case KEYCODE_BACKSPACE:     return ImGuiKey_Backspace;
        case KEYCODE_TAB:           return ImGuiKey_Tab;
        case KEYCODE_LEFTBRACKET:   return ImGuiKey_LeftBracket;
        case KEYCODE_RIGHTBRACKET:  return ImGuiKey_RightBracket;
        case KEYCODE_BACKSLASH:     return ImGuiKey_Backslash;
        case KEYCODE_CAPSLOCK:      return ImGuiKey_CapsLock;
        case KEYCODE_SEMICOLON:     return ImGuiKey_Semicolon;
        case KEYCODE_APOSTROPHE:    return ImGuiKey_Apostrophe;
        case KEYCODE_ENTER:         return ImGuiKey_Enter;
        case KEYCODE_COMMA:         return ImGuiKey_Comma;
        case KEYCODE_PERIOD:        return ImGuiKey_Period;
        case KEYCODE_SLASH:         return ImGuiKey_Slash;
        case KEYCODE_SPACE:         return ImGuiKey_Space;
        case KEYCODE_LEFTSHIFT:     return ImGuiKey_LeftShift;
        case KEYCODE_RIGHTSHIFT:    return ImGuiKey_RightShift;
        case KEYCODE_LEFTCTRL:      return ImGuiKey_LeftCtrl;
        case KEYCODE_RIGHTCTRL:     return ImGuiKey_RightCtrl;
        case KEYCODE_LEFTALT:       return ImGuiKey_LeftAlt;
        case KEYCODE_RIGHTALT:      return ImGuiKey_RightAlt;
        case KEYCODE_UPARROW:       return ImGuiKey_UpArrow;
        case KEYCODE_RIGHTARROW:    return ImGuiKey_RightArrow;
        case KEYCODE_DOWNARROW:     return ImGuiKey_DownArrow;
        case KEYCODE_LEFTARROW:     return ImGuiKey_LeftArrow;
        default:                    return ImGuiKey_None;
    }
}





// Tracks left/right modifier keys and forwards the combined modifier state, which ImGui uses for shortcuts
static void UI_UpdateModifiers(ImGuiIO* io, KeyCode key, bool down)
{
    switch (key)
    {
        case KEYCODE_LEFTCTRL:   left_ctrl = down;   break;
        case KEYCODE_RIGHTCTRL:  right_ctrl = down;  break;
        case KEYCODE_LEFTSHIFT:  left_shift = down;  break;
        case KEYCODE_RIGHTSHIFT: right_shift = down; break;
        case KEYCODE_LEFTALT:    left_alt = down;    break;
        case KEYCODE_RIGHTALT:   right_alt = down;   break;
        default:                 return;
    }

    ImGuiIO_AddKeyEvent(io, ImGuiMod_Ctrl, left_ctrl || right_ctrl);
    ImGuiIO_AddKeyEvent(io, ImGuiMod_Shift, left_shift || right_shift);
    ImGuiIO_AddKeyEvent(io, ImGuiMod_Alt, left_alt || right_alt);
}





// Queues engine events for ImGui. Capture flags come from the previous frame.
bool UI_ProcessEvent(Event* e)
{
    if (!ui_context || !e)
        return false;

    ImGuiIO* io = igGetIO_Nil();

    switch (e->type)
    {
        case EVENT_MOUSE_MOVED:
            ImGuiIO_AddMousePosEvent(io, e->mouse_state.x, e->mouse_state.y);
            return io->WantCaptureMouse;

        case EVENT_MOUSE_BUTTON_PRESSED:
        case EVENT_MOUSE_BUTTON_RELEASED:
        {
            int button = -1;
            if (e->mouse_button.button == MOUSE_BUTTON_LEFT)
                button = 0;
            else if (e->mouse_button.button == MOUSE_BUTTON_RIGHT)
                button = 1;
            else if (e->mouse_button.button == MOUSE_BUTTON_MIDDLE)
                button = 2;

            if (button != -1)
                ImGuiIO_AddMouseButtonEvent(io, button, e->type == EVENT_MOUSE_BUTTON_PRESSED);

            return io->WantCaptureMouse;
        }

        case EVENT_MOUSEWHEEL_SCROLLED:
            ImGuiIO_AddMouseWheelEvent(io, 0.0f, e->mouse_scroll.delta_y);
            return io->WantCaptureMouse;

        case EVENT_KEY_PRESSED:
        case EVENT_KEY_RELEASED:
        {
            bool down = e->type == EVENT_KEY_PRESSED;
            UI_UpdateModifiers(io, e->key.key, down);
            ImGuiKey key = UI_TranslateKey(e->key.key);
            if (key != ImGuiKey_None)
                ImGuiIO_AddKeyEvent(io, key, down);
            return io->WantCaptureKeyboard;
        }

        case EVENT_TEXT_INPUT:
            ImGuiIO_AddInputCharactersUTF8(io, e->text_input.text);
            return io->WantCaptureKeyboard;

        case EVENT_WINDOW_FOCUS_GAINED:
            ImGuiIO_AddFocusEvent(io, true);
            return false;

        case EVENT_WINDOW_FOCUS_LOST:
            // ImGui releases all keys on focus loss, so the tracked modifiers must follow
            ImGuiIO_AddFocusEvent(io, false);
            left_ctrl = right_ctrl = left_shift = right_shift = left_alt = right_alt = false;
            return false;

        default:
            return false;
    }
}





// Returns if the UI wants text input to be accepted
bool UI_WantsTextInput()
{
    if (!ui_context)
        return false;

    return igGetIO_Nil()->WantTextInput;
}





// Supplies clipboard operations from the engine integration layer
void UI_SetClipboardCallbacks(UIClipboardSetCallback set_text, UIClipboardGetCallback get_text, UIClipboardFreeCallback free_text)
{
    clipboard_set_text = set_text;
    clipboard_get_text = get_text;
    clipboard_free_text = free_text;
}





// Supplies texture operations from the engine integration layer
void UI_SetTextureCallbacks(UITextureCreateCallback create_texture, UITextureDestroyCallback destroy_texture, void* user_data)
{
    texture_create = create_texture;
    texture_destroy = destroy_texture;
    texture_user_data = user_data;
}





// Starts a new ImGui frame, discarding one that was never built
void UI_BeginFrame(uint32_t width, uint32_t height, float delta_time)
{
    if (!ui_context)
        return;

    if (frame_open)
        igEndFrame();

    ImGuiIO* io = igGetIO_Nil();
    io->DisplaySize = (ImVec2_c){ (float)width, (float)height };
    io->DeltaTime = delta_time > 0.0f ? delta_time : (1.0f / 60.0f);
    igNewFrame();

    frame_open = true;
    layout_depth = 0;
    has_pending_tooltip = false;
}





// Handles the texture requests ImGui made while building the frame.
// Destroys are safe immediately because the render thread drains submitted frames before running renderer commands.
static void UI_UpdateTextures(void)
{
    ImGuiPlatformIO* platform_io = igGetPlatformIO_Nil();

    for (int i = 0; i < platform_io->Textures.Size; i++)
    {
        ImTextureData* texture = platform_io->Textures.Data[i];

        if (texture->Status == ImTextureStatus_WantDestroy)
        {
            if (texture_destroy && texture->TexID != ImTextureID_Invalid)
                texture_destroy(texture_user_data, (TextureHandle){ (uint32_t)texture->TexID });

            ImTextureData_SetTexID(texture, ImTextureID_Invalid);
            ImTextureData_SetStatus(texture, ImTextureStatus_Destroyed);
        }
        else if (texture->Status == ImTextureStatus_WantCreate || texture->Status == ImTextureStatus_WantUpdates)
        {
            // The renderer has no partial texture uploads, so updates replace the whole texture
            if (!texture_create || !texture->Pixels || texture->Format != ImTextureFormat_RGBA32)
                continue;

            TextureHandle created = texture_create(texture_user_data, texture->Pixels, (uint32_t)texture->Width, (uint32_t)texture->Height);
            if (created.id == 0)
            {
                Log_Warning("WARNING: Failed to upload an immediate UI texture");
                continue;
            }

            if (texture_destroy && texture->TexID != ImTextureID_Invalid)
                texture_destroy(texture_user_data, (TextureHandle){ (uint32_t)texture->TexID });

            ImTextureData_SetTexID(texture, (ImTextureID)created.id);
            ImTextureData_SetStatus(texture, ImTextureStatus_OK);
        }
    }
}





// Converts immediate-mode commands on the update thread into an immutable draw list
bool UI_BuildDrawList(OverlayDrawList* draw_list)
{
    if (!draw_list)
        return false;

    OverlayDrawList_Reset(draw_list);
    if (!ui_context || !frame_open)
        return true;

    igRender();
    frame_open = false;
    UI_UpdateTextures();

    ImDrawData* draw_data = igGetDrawData();
    if (!draw_data || !draw_data->Valid || draw_data->TotalVtxCount <= 0 || draw_data->TotalIdxCount <= 0)
        return true;

    // Every window is merged into one draw list that uses 16-bit indices
    if (draw_data->TotalVtxCount > 65535)
        return false;

    uint32_t command_capacity = 0;
    for (int n = 0; n < draw_data->CmdLists.Size; n++)
        command_capacity += (uint32_t)draw_data->CmdLists.Data[n]->CmdBuffer.Size;

    OverlayVertex* vertices = (OverlayVertex*)malloc((size_t)draw_data->TotalVtxCount * sizeof(OverlayVertex));
    uint16_t* indices = (uint16_t*)malloc((size_t)draw_data->TotalIdxCount * sizeof(uint16_t));
    OverlayDrawCmd* commands = command_capacity > 0 ? (OverlayDrawCmd*)malloc(command_capacity * sizeof(OverlayDrawCmd)) : NULL;

    bool success = false;
    if (vertices && indices && (commands || command_capacity == 0))
    {
        float display_w = draw_data->DisplaySize.x;
        float display_h = draw_data->DisplaySize.y;

        uint32_t vertex_base = 0;
        uint32_t index_base = 0;
        uint32_t command_count = 0;

        for (int n = 0; n < draw_data->CmdLists.Size; n++)
        {
            ImDrawList* list = draw_data->CmdLists.Data[n];

            // Each list indexes its own vertices, so indices are rebased onto the merged buffer
            memcpy(&vertices[vertex_base], list->VtxBuffer.Data, (size_t)list->VtxBuffer.Size * sizeof(ImDrawVert));
            for (int i = 0; i < list->IdxBuffer.Size; i++)
                indices[index_base + (uint32_t)i] = (uint16_t)(list->IdxBuffer.Data[i] + vertex_base);

            for (int c = 0; c < list->CmdBuffer.Size; c++)
            {
                ImDrawCmd* cmd = &list->CmdBuffer.Data[c];
                if (cmd->UserCallback || cmd->ElemCount == 0)
                    continue;

                float clip_x0 = fmaxf(cmd->ClipRect.x - draw_data->DisplayPos.x, 0.0f);
                float clip_y0 = fmaxf(cmd->ClipRect.y - draw_data->DisplayPos.y, 0.0f);
                float clip_x1 = fminf(cmd->ClipRect.z - draw_data->DisplayPos.x, display_w);
                float clip_y1 = fminf(cmd->ClipRect.w - draw_data->DisplayPos.y, display_h);

                // The overlay renderer treats an empty clip rect as unclipped
                if (clip_x1 <= clip_x0 || clip_y1 <= clip_y0)
                    continue;

                // Resolved directly because ImDrawCmd_GetTexID asserts on a texture that failed to upload
                ImTextureID texture_id = cmd->TexRef._TexData ? cmd->TexRef._TexData->TexID : cmd->TexRef._TexID;

                OverlayDrawCmd* output = &commands[command_count++];
                output->index_offset = index_base + cmd->IdxOffset;
                output->index_count = cmd->ElemCount;
                output->texture = (TextureHandle){ (uint32_t)texture_id };
                output->clip_x = clip_x0;
                output->clip_y = clip_y0;
                output->clip_w = clip_x1 - clip_x0;
                output->clip_h = clip_y1 - clip_y0;
                output->flags = 0;
            }

            vertex_base += (uint32_t)list->VtxBuffer.Size;
            index_base += (uint32_t)list->IdxBuffer.Size;
        }

        // The frame-owned list copies the temporary data before it is freed
        success = OverlayDrawList_Assign(draw_list, vertices, vertex_base, indices, index_base, commands, command_count);
    }

    free(vertices);
    free(indices);
    free(commands);
    
    return success;
}





// Returns the layout of the innermost window or group
static UILayout* UI_CurrentLayout(void)
{
    if (layout_depth <= 0 || layout_depth > UI_LAYOUT_STACK_SIZE)
        return NULL;

    return &layout_stack[layout_depth - 1];
}





// Starts a fresh layout for a window or group. The depth is still tracked past the stack size so pops stay balanced.
static UILayout* UI_PushLayout(void)
{
    layout_depth++;

    UILayout* layout = UI_CurrentLayout();
    if (layout)
        memset(layout, 0, sizeof(*layout));

    return layout;
}





// Restores the layout of the enclosing window or group
static void UI_PopLayout(void)
{
    if (layout_depth > 0)
        layout_depth--;
}





// Places the next widget in the current layout row and returns its cell size. A zero size means ImGui's default.
static ImVec2_c UI_ItemBegin(void)
{
    ImVec2_c size = { 0.0f, 0.0f };

    UILayout* row = UI_CurrentLayout();
    if (!row || row->cols <= 0)
        return size;

    float spacing = igGetStyle()->ItemSpacing.x;
    float width = row->item_width;

    if (width <= 0.0f)
        width = (row->row_width - spacing * (float)(row->cols - 1)) / (float)row->cols;

    if (width < 1.0f)
        width = 1.0f;

    int column = row->index % row->cols;
    if (column > 0)
        igSameLine(row->row_start_x + (float)column * (width + spacing), 0.0f);

    row->index++;

    igSetNextItemWidth(width);
    size.x = width;
    size.y = row->height;

    return size;
}





// Shows a pending tooltip if the widget that was just submitted is hovered
static void UI_ItemEnd(void)
{
    if (!has_pending_tooltip)
        return;

    if (igIsItemHovered(ImGuiHoveredFlags_ForTooltip))
        igSetTooltip("%s", pending_tooltip);

    has_pending_tooltip = false;
}





// Starts a new layout row in the current window or group
static void UI_SetLayoutRow(float item_height, float item_width, int cols)
{
    UILayout* row = UI_CurrentLayout();
    
    if (!row)
        return;

    row->cols = cols > 0 ? cols : 0;
    row->index = 0;
    row->height = item_height;
    row->item_width = item_width;
    row->row_width = igGetContentRegionAvail().x;
    row->row_start_x = igGetCursorPosX();
}





// Returns the persistent open flag of a closable window, or NULL if there is no room to track it
static bool* UI_GetWindowOpenState(const char* id)
{
    ImGuiID key = igGetID_Str(id);

    for (int i = 0; i < window_open_state_count; i++)
    {
        if (window_open_states[i].id == key)
            return &window_open_states[i].open;
    }

    if (window_open_state_count >= UI_MAX_CLOSABLE_WINDOWS)
        return NULL;

    window_open_states[window_open_state_count].id = key;
    window_open_states[window_open_state_count].open = true;

    return &window_open_states[window_open_state_count++].open;
}





// Converts engine window flags, which enable features, into ImGui flags, which disable them
static ImGuiWindowFlags UI_TranslateWindowFlags(int flags)
{
    ImGuiWindowFlags result = ImGuiWindowFlags_None;

    if (!(flags & UI_WINDOW_MOVABLE))
        result |= ImGuiWindowFlags_NoMove;
    if (!(flags & UI_WINDOW_SCALABLE))
        result |= ImGuiWindowFlags_NoResize;
    if (!(flags & UI_WINDOW_TITLE))
        result |= ImGuiWindowFlags_NoTitleBar;
    if (!(flags & UI_WINDOW_MINIMIZABLE))
        result |= ImGuiWindowFlags_NoCollapse;
    if (flags & UI_WINDOW_NO_SCROLLBAR)
        result |= ImGuiWindowFlags_NoScrollbar;
    if (flags & UI_WINDOW_BACKGROUND)
        result |= ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoFocusOnAppearing;
    if (flags & UI_WINDOW_NO_INPUT)
        result |= ImGuiWindowFlags_NoInputs;

    return result;
}





// Starts rendering a UI window with chosen flags
bool UI_BeginWindow(const char* id, const char* title, float x, float y, float width, float height, int flags)
{
    // "###" keeps the window's identity on the id while the visible title is free to change
    char label[512];
    snprintf(label, sizeof(label), "%s###%s", title ? title : "", id ? id : "");

    UILayout* layout = UI_PushLayout();

    bool* open = (flags & UI_WINDOW_CLOSABLE) ? UI_GetWindowOpenState(id ? id : "") : NULL;

    if (open && !*open)
    {
        if (layout)
            layout->window_hidden = true;

        return false;
    }

    igSetNextWindowPos((ImVec2_c){ x, y }, ImGuiCond_FirstUseEver, (ImVec2_c){ 0.0f, 0.0f });
    igSetNextWindowSize((ImVec2_c){ width, height }, ImGuiCond_FirstUseEver);

    bool bordered = (flags & UI_WINDOW_BORDERED) != 0;
    if (!bordered)
        igPushStyleVar_Float(ImGuiStyleVar_WindowBorderSize, 0.0f);

    bool visible = igBegin(label, open, UI_TranslateWindowFlags(flags));

    if (!bordered)
        igPopStyleVar(1);

    return visible;
}





// Ends immediate rendering of a UI window. Must be called even when UI_BeginWindow returned false.
void UI_EndWindow()
{
    UILayout* layout = UI_CurrentLayout();
    bool hidden = layout && layout->window_hidden;
    UI_PopLayout();

    if (!hidden)
        igEnd();
}





// Lays a dynamic row in a UI window
void UI_LayoutRowDynamic(float item_height, int cols)
{
    UI_SetLayoutRow(item_height, 0.0f, cols);
}





// Lays a fixed-width row in a UI window
void UI_LayoutRowStatic(float item_height, int item_width, int cols)
{
    UI_SetLayoutRow(item_height, (float)item_width, cols);
}





// Draws a UI button with a label
bool UI_Button(const char* label)
{
    ImVec2_c size = UI_ItemBegin();
    bool clicked = igButton(label, size);
    UI_ItemEnd();

    return clicked;
}





// Draws a basic label in a window
void UI_Label(const char* text)
{
    UI_ItemBegin();
    igTextUnformatted(text, NULL);
    UI_ItemEnd();
}





// Draws a label that wraps to fit its layout bounds
void UI_LabelWrapped(const char* text)
{
    ImVec2_c size = UI_ItemBegin();
    igPushTextWrapPos(size.x > 0.0f ? igGetCursorPosX() + size.x : 0.0f);
    igTextUnformatted(text, NULL);
    igPopTextWrapPos();
    UI_ItemEnd();
}





// Draws an item that can be selected and deselected
bool UI_Selectable(const char* label, bool* selected)
{
    ImVec2_c size = UI_ItemBegin();
    bool changed = igSelectable_BoolPtr(label, selected, ImGuiSelectableFlags_None, size);
    UI_ItemEnd();
    return changed;
}





// Rounds a slider value to the nearest step from its minimum
static float UI_SnapFloat(float value, float min, float max, float step)
{
    float snapped = min + roundf((value - min) / step) * step;
    return snapped < min ? min : (snapped > max ? max : snapped);
}



static int UI_SnapInt(int value, int min, int max, int step)
{
    int snapped = min + ((value - min + step / 2) / step) * step;
    return snapped < min ? min : (snapped > max ? max : snapped);
}





// Draws a slider that counts in floats
bool UI_SliderFloat(float min, float* val, float max, float step)
{
    UI_ItemBegin();
    igPushID_Ptr(val);

    bool changed = igSliderFloat("##value", val, min, max, "%.3f", ImGuiSliderFlags_None);
    igPopID();

    if (changed && step > 0.0f)
        *val = UI_SnapFloat(*val, min, max, step);

    UI_ItemEnd();
    return changed;
}





// Draws a slider that counts in ints
bool UI_SliderInt(int min, int* val, int max, int step)
{
    UI_ItemBegin();
    igPushID_Ptr(val);

    bool changed = igSliderInt("##value", val, min, max, "%d", ImGuiSliderFlags_None);
    igPopID();

    if (changed && step > 1)
        *val = UI_SnapInt(*val, min, max, step);

    UI_ItemEnd();
    return changed;
}





// Draws an optionally interactive progress bar
bool UI_ProgressBar(uint32_t* value, uint32_t max, bool modifiable)
{
    ImVec2_c size = UI_ItemBegin();
    bool changed = false;

    if (modifiable)
    {
        uint32_t min = 0;
        igPushID_Ptr(value);
        changed = igSliderScalar("##value", ImGuiDataType_U32, value, &min, &max, "%u", ImGuiSliderFlags_None);
        igPopID();
    }
    else
    {
        float fraction = max > 0 ? (float)*value / (float)max : 0.0f;
        igProgressBar(fraction, size, NULL);
    }

    UI_ItemEnd();
    return changed;
}





// Draws a checkbox
bool UI_Checkbox(const char* label, bool* active)
{
    UI_ItemBegin();
    bool clicked = igCheckbox(label, active);
    UI_ItemEnd();
    return clicked;
}





// Draws an active/non-active radio button 
bool UI_RadioButton(const char* label, bool active)
{
    UI_ItemBegin();
    bool clicked = igRadioButton_Bool(label, active);
    UI_ItemEnd();
    return clicked;
}





// Builds a drag format that shows the property name inside the field, escaping '%' in the name
static void UI_BuildPropertyFormat(char* format, size_t format_size, const char* name, const char* value_format)
{
    size_t length = 0;

    for (const char* c = name ? name : ""; *c && length + 2 < format_size; c++)
    {
        if (*c == '%')
            format[length++] = '%';

        format[length++] = *c;
    }

    snprintf(format + length, format_size - length, ": %s", value_format);
}





// Draws an int property that can be dragged or typed into. ImGui drags have no increment buttons, so step is unused.
void UI_PropertyInt(const char* name, int min, int* val, int max, int step, float inc_per_pixel)
{
    (void)step;

    char format[256];
    UI_BuildPropertyFormat(format, sizeof(format), name, "%d");

    UI_ItemBegin();
    igPushID_Ptr(val);
    igDragInt("##property", val, inc_per_pixel, min, max, format, ImGuiSliderFlags_AlwaysClamp);
    igPopID();
    UI_ItemEnd();
}





// Draws a float property that can be dragged or typed into. ImGui drags have no increment buttons, so step is unused.
void UI_PropertyFloat(const char* name, float min, float* val, float max, float step, float inc_per_pixel)
{
    (void)step;

    char format[256];
    UI_BuildPropertyFormat(format, sizeof(format), name, "%.3f");

    UI_ItemBegin();
    igPushID_Ptr(val);
    igDragFloat("##property", val, inc_per_pixel, min, max, format, ImGuiSliderFlags_AlwaysClamp);
    igPopID();
    UI_ItemEnd();
}





// Draws a color picker with the output pointer
bool UI_ColorPicker(Color* color)
{
    float rgba[4] = { color->r, color->g, color->b, color->a };

    UI_ItemBegin();
    igPushID_Ptr(color);
    bool changed = igColorPicker4("##color", rgba, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_NoSidePreview, NULL);
    igPopID();
    UI_ItemEnd();

    if (changed)
    {
        color->r = rgba[0];
        color->g = rgba[1];
        color->b = rgba[2];
        color->a = rgba[3];
    }

    return changed;
}





// Draws a combo box. ImGui sizes the popup to the combo's width, so only the height is used.
bool UI_Combo(const char** items, int count, int* selected, int item_height, float width, float height)
{
    (void)width;
    int max_visible_items = (item_height > 0 && height > 0.0f) ? (int)(height / (float)item_height) : -1;
    if (max_visible_items < 1)
        max_visible_items = -1;

    UI_ItemBegin();
    igPushID_Ptr(selected);
    bool changed = igCombo_Str_arr("##combo", selected, (const char* const*)items, count, max_visible_items);

    igPopID();
    UI_ItemEnd();

    return changed;
}





// Draws a text box for input, max_len is the buffer size including the terminator.
void UI_TextBox(char* buffer, int max_len)
{
    if (!buffer || max_len <= 0)
        return;

    UI_ItemBegin();
    igPushID_Ptr(buffer);
    igInputText("##text", buffer, (size_t)max_len, ImGuiInputTextFlags_None, NULL, NULL);
    igPopID();
    UI_ItemEnd();
}





// Draws a multiline text input area. max_len is the buffer size including the terminator.
void UI_TextArea(char* buffer, int max_len)
{
    if (!buffer || max_len <= 0)
        return;

    ImVec2_c size = UI_ItemBegin();

    igPushID_Ptr(buffer);
    igInputTextMultiline("##text", buffer, (size_t)max_len, size, ImGuiInputTextFlags_None, NULL, NULL);
    igPopID();
    UI_ItemEnd();
}





// Starts a scrollable group panel in the next layout cell
bool UI_BeginGroup(const char* id, const char* title, int flags)
{
    ImVec2_c size = UI_ItemBegin();
    ImGuiChildFlags child_flags = (flags & UI_WINDOW_BORDERED) ? ImGuiChildFlags_Borders : ImGuiChildFlags_None;
    ImGuiWindowFlags window_flags = (flags & UI_WINDOW_NO_SCROLLBAR) ? ImGuiWindowFlags_NoScrollbar : ImGuiWindowFlags_None;

    if (!igBeginChild_Str(id, size, child_flags, window_flags))
    {
        // ImGui requires EndChild even for a clipped child, but UI_EndGroup is only called on success
        igEndChild();
        UI_ItemEnd();
        return false;
    }

    // Widgets inside the group would otherwise consume a tooltip meant for the group itself
    if (has_pending_tooltip)
    {
        if (igIsWindowHovered(ImGuiHoveredFlags_ChildWindows))
            igSetTooltip("%s", pending_tooltip);

        has_pending_tooltip = false;
    }

    if ((flags & UI_WINDOW_TITLE) && title && title[0] != '\0')
        igSeparatorText(title);

    UI_PushLayout();
    return true;
}





// Ends the current group. Only call this when UI_BeginGroup returned true.
void UI_EndGroup(void)
{
    UI_PopLayout();
    igEndChild();
    UI_ItemEnd();
}





// Draws a horizontal separator using the provided color. ImGui separators cannot be rounded.
void UI_Separator(Color color, bool rounded)
{
    (void)rounded;

    UI_ItemBegin();
    igPushStyleColor_Vec4(ImGuiCol_Separator, (ImVec4_c){ color.r, color.g, color.b, color.a });
    igSeparator();
    igPopStyleColor(1);
    UI_ItemEnd();
}





// Shows a tooltip when the next submitted widget is hovered over. The text is copied since callers may pass temporaries.
void UI_Tooltip(const char* text)
{
    if (!text)
        return;

    snprintf(pending_tooltip, sizeof(pending_tooltip), "%s", text);
    has_pending_tooltip = true;
}





// Writes one element color into every ImGui style color it drives
static void UI_ApplyElementColor(ImGuiStyle* style, int element, ImVec4_c color)
{
    for (int i = 0; i < UI_MAX_COLOR_TARGETS && element_color_targets[element][i] >= 0; i++)
        style->Colors[element_color_targets[element][i]] = color;
}



static ImVec4_c UI_ColorFromBytes(const uint8_t rgba[4])
{
    return (ImVec4_c){ rgba[0] / 255.0f, rgba[1] / 255.0f, rgba[2] / 255.0f, rgba[3] / 255.0f };
}



// Applies a full element color table on top of the current style
static void UI_ApplyThemeTable(ImGuiStyle* style, const uint8_t table[UI_COLOR_COUNT][4])
{
    for (int i = 0; i < UI_COLOR_COUNT; i++)
        UI_ApplyElementColor(style, i, UI_ColorFromBytes(table[i]));

    // Several elements share FrameBg, and the edit color is the one every framed widget should end up with
    UI_ApplyElementColor(style, UI_COLOR_EDIT, UI_ColorFromBytes(table[UI_COLOR_EDIT]));
}





// Sets the theme of the UI globally
void UI_SetTheme(int theme_id)
{
    if (!ui_context)
        return;

    ImGuiStyle* style = igGetStyle();

    if (theme_id == 1)
    {
        // Light
        igStyleColorsLight(style);
    }
    else if (theme_id == 2)
    {
        // Red
        igStyleColorsDark(style);
        UI_ApplyThemeTable(style, theme_red);
    }
    else if (theme_id == 3)
    {
        // Blue
        igStyleColorsLight(style);
        UI_ApplyThemeTable(style, theme_blue);
    }
    else
    {
        // Dark (Default)
        igStyleColorsDark(style);
    }
}





// Sets the color style of a specific UI element
void UI_SetElementStyleColor(int element_color_id, Color color)
{
    if (!ui_context || element_color_id < 0 || element_color_id >= UI_COLOR_COUNT)
        return;
    
    UI_ApplyElementColor(igGetStyle(), element_color_id, (ImVec4_c){ color.r, color.g, color.b, color.a });
}