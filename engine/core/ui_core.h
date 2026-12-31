#ifndef CORE_UI_H
#define CORE_UI_H

#include "event_core.h"
#include "color_core.h"
#include "overlay_core.h"



typedef bool (*UIClipboardSetCallback)(const char* text);
typedef char* (*UIClipboardGetCallback)(void);
typedef void (*UIClipboardFreeCallback)(char* text);

typedef TextureHandle (*UITextureCreateCallback)(void* user_data, const void* rgba_pixels, uint32_t width, uint32_t height);
typedef void (*UITextureDestroyCallback)(void* user_data, TextureHandle texture);





/// Initializes the ImGui-backed UI context with the dark theme (idempotent).
/// @return false if context creation fails.
bool UI_Init();

/// Destroys the UI context and releases cached clipboard text.
/// @note Does not destroy GPU font textures; the renderer owns them and should already be shut down.
void UI_Shutdown();

/// Forwards a single engine event to ImGui.
/// @return Whether the UI wanted to capture the event, based on the previous frame's state (false if uninitialized or `e` is NULL).
/// @note Ignores horizontal scroll (`delta_x`) and resets tracked modifiers on `EVENT_WINDOW_FOCUS_LOST`.
bool UI_ProcessEvent(Event* e);

/// Returns whether the UI currently requests text input (safe to call multiple times per frame).
bool UI_WantsTextInput();

/// Registers optional clipboard callbacks so core UI stays decoupled from platform code.
/// @param get_text Must return owned text releasable by `free_text`; cached until the next get or `UI_Shutdown`.
void UI_SetClipboardCallbacks(UIClipboardSetCallback set_text, UIClipboardGetCallback get_text, UIClipboardFreeCallback free_text);

/// Registers texture create/destroy callbacks used to upload and replace the UI font atlas.
void UI_SetTextureCallbacks(UITextureCreateCallback create_texture, UITextureDestroyCallback destroy_texture, void* user_data);

/// Starts a UI frame for widget submission (ended by `UI_BuildDrawList`).
/// Discards any unbuilt previous frame; `delta_time <= 0` defaults to `1 / 60` s. No-op if uninitialized.
void UI_BeginFrame(uint32_t width, uint32_t height, float delta_time);

/// Ends the current UI frame, updates UI textures, and copies draw data into `draw_list`.
/// @return false if `draw_list` is NULL, total vertices exceed 65535, or allocation/copy fails; true otherwise (even if empty or uninitialized).
bool UI_BuildDrawList(OverlayDrawList* draw_list);





/// Window behavior flags (combine with bitwise OR).
/// @note `UI_WINDOW_SCROLL_AUTO_HIDE` and `UI_WINDOW_SCALE_LEFT` are currently ignored.
typedef enum UIWindowFlags
{
    UI_WINDOW_BORDERED          = 1 << 0,
    UI_WINDOW_MOVABLE           = 1 << 1,
    UI_WINDOW_SCALABLE          = 1 << 2,
    UI_WINDOW_CLOSABLE          = 1 << 3,
    UI_WINDOW_MINIMIZABLE       = 1 << 4,
    UI_WINDOW_NO_SCROLLBAR      = 1 << 5,
    UI_WINDOW_TITLE             = 1 << 6,
    UI_WINDOW_SCROLL_AUTO_HIDE  = 1 << 7,
    UI_WINDOW_BACKGROUND        = 1 << 8,
    UI_WINDOW_SCALE_LEFT        = 1 << 9,
    UI_WINDOW_NO_INPUT          = 1 << 10,
    UI_WINDOW_DEFAULT           = (1 << 0) | (1 << 1) | (1 << 2) | (1 << 4) | (1 << 6)
} UIWindowFlags;





// --- UI Widget functions ---

/// Begins a UI window using `id` for persistent state and `title` for the display label.
/// Initial position/size apply only on first use.
/// @param flags Bitmask of `UIWindowFlags`. Up to 32 closable windows can be tracked.
/// @return false if hidden, collapsed, or closed.
/// @warning Always pair with `UI_EndWindow()`, even when this returns false.
bool UI_BeginWindow(const char* id, const char* title, float x, float y, float width, float height, int flags);

/// Ends the current UI window (must be called even if `UI_BeginWindow` returned false).
void UI_EndWindow(void);

/// Sets the next row layout to `cols` equal-width dynamic columns (`cols <= 0` restores default layout).
void UI_LayoutRowDynamic(float item_height, int cols);

/// Sets the next row layout to `cols` fixed-width columns (`cols <= 0` restores default layout).
void UI_LayoutRowStatic(float item_height, int item_width, int cols);

/// Draws a button and returns true on the frame it is clicked.
bool UI_Button(const char* label);

/// Draws an unwrapped text label.
void UI_Label(const char* text);

/// Draws a text label wrapped to the current layout cell width (or window width if unlayouted).
void UI_LabelWrapped(const char* text);

/// Draws a toggleable selectable item, updating `*selected` when clicked.
bool UI_Selectable(const char* label, bool* selected);

/// Draws a float slider, snapping `*val` to `step` when changed and `step > 0`.
bool UI_SliderFloat(float min, float* val, float max, float step);

/// Draws an integer slider, snapping `*val` to `step` when changed and `step > 1`.
bool UI_SliderInt(int min, int* val, int max, int step);

/// Draws a progress bar, or an interactive uint32 slider in `[0, max]` when `modifiable` is true.
/// @return True when modified (always false when read-only or `value` is NULL).
bool UI_ProgressBar(uint32_t* value, uint32_t max, bool modifiable);

/// Draws a checkbox toggling `*active`; returns true when changed.
bool UI_Checkbox(const char* label, bool* active);

/// Draws a radio button displaying `active`; returns true when clicked.
bool UI_RadioButton(const char* label, bool active);

/// Draws a draggable/editable integer property clamped to `[min, max]`, displaying `name`.
void UI_PropertyInt(const char* name, int min, int* val, int max, float inc_per_pixel);

/// Draws a draggable/editable float property clamped to `[min, max]`, displaying `n
void UI_PropertyFloat(const char* name, float min, float* val, float max, float inc_per_pixel);

/// Draws an RGBA color picker updating `*color` on change (false if `color` is NULL).
bool UI_ColorPicker(Color* color);

/// Draws a combo box; `max_visible_items < 1` uses the default popup height.
bool UI_Combo(const char** items, int count, int* selected, int max_visible_items);

/// Draws a single-line text input (no-op if `buffer` is
void UI_TextBox(char* buffer, int max_len);

/// Draws a multiline text input sized to the current layout cell (no-op if `buffer` is NULL or `max_len <= 0`; `max_len` includes the null terminator).
void UI_TextArea(char* buffer, int max_len);

/// Begins a scrollable child group panel in the current layout cell.
/// Only honors `UI_WINDOW_BORDERED`, `UI_WINDOW_NO_SCROLLBAR`, and `UI_WINDOW_TITLE` from `flags`.
/// @warning Only call `UI_EndGroup()` when this returns true.
bool UI_BeginGroup(const char* id, const char* title, int flags);

/// Ends the current group (call only if `UI_BeginGroup` returned true).
void UI_EndGroup(void);

/// Draws a horizontal separator line in `color`.
void UI_Separator(Color color);

/// Queues a tooltip shown when the next submitted widget (or group) is hovered.
/// Copies up to 511 characters; overwrites any previous unused tooltip. No-op if NULL.
void UI_Tooltip(const char* text);





// --- Theming functions ---

/// Applies a global theme: 0 (or unknown) = Dark, 1 = Light, 2 = Red, 3 = Blue (no-op if uninitialized).
void UI_SetTheme(int theme_id);

/// Overrides the style color for a UI element ID in `[0, 28)` (no-op if uninitialized or out of range).
void UI_SetElementStyleColor(int element_color_id, Color color);





#endif // CORE_UI_H