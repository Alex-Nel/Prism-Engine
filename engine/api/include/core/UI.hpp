#pragma once

#include "PrismAPI.hpp"
#include "Color.hpp"
#include <string>
#include <vector>
#include <cstdint>


namespace Prism
{
    /// Built-in color theme presets for immediate-mode UI.
    enum class UITheme
    {
        Dark = 0,
        Light = 1,
        Red = 2,
        Blue = 3
    };



    /// Styleable immediate-mode UI element color slots.
    enum class UIElement
    {
        Text = 0,
        Window,
        Header,
        Border,
        Button,
        ButtonHover,
        ButtonActive,
        Toggle,
        ToggleHover,
        ToggleCursor,
        Select,
        SelectActive,
        Slider,
        SliderCursor,
        SliderCursorHover,
        SliderCursorActive,
        Property,
        Edit,
        EditCursor,
        Combo,
        Chart,
        ChartColor,
        ChartColorHighlight,
        Scrollbar,
        ScrollbarCursor,
        ScrollbarCursorHover,
        ScrollbarCursorActive,
        TabHeader
    };



    /// Immediate-mode UI window behavior flags (combine with bitwise OR).
    /// @note `ScrollAutoHide` and `ScaleLeft` are currently ignored by the backend.
    enum class WindowFlags
    {
        None              = 0,
        Bordered          = 1 << 0,
        Movable           = 1 << 1,
        Scalable          = 1 << 2,
        Closable          = 1 << 3,
        Minimizable       = 1 << 4,
        NoScrollbar       = 1 << 5,
        Title             = 1 << 6,
        ScrollAutoHide    = 1 << 7,
        Background        = 1 << 8,
        ScaleLeft         = 1 << 9,
        NoInput           = 1 << 10,
        Default           = (1 << 0) | (1 << 1) | (1 << 2) | (1 << 4) | (1 << 6)
    };



    inline WindowFlags operator|(WindowFlags a, WindowFlags b) {
        return static_cast<WindowFlags>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
    }
    inline WindowFlags operator&(WindowFlags a, WindowFlags b) {
        return static_cast<WindowFlags>(static_cast<uint32_t>(a) & static_cast<uint32_t>(b));
    }



    class PRISM_API UI
    {
    public:
        UI() = delete;

        /// Starts a UI window whose `title` also serves as its persistent identity (must stay constant each frame).
        /// @return False if hidden, collapsed, or closed.
        /// @warning Always pair with `EndWindow()`, even when this returns false.
        static bool BeginWindow(const std::string& title, float x, float y, float width, float height, WindowFlags flags = WindowFlags::Default);

        /// Starts a UI window with separate persistent `id` and freely changing display `title`.
        /// @return False if hidden, collapsed, or closed.
        /// @warning Always pair with `EndWindow()`, even when this returns false.
        static bool BeginWindow(const std::string& id, const std::string& title, float x, float y, float width, float height, WindowFlags flags = WindowFlags::Default);

        /// Ends the current UI window (must be called even if `BeginWindow` returned false).
        static void EndWindow();

        /// Sets the next row layout to `cols` equal-width dynamic columns (`cols <= 0` restores default).
        static void LayoutRowDynamic(float item_height, int cols);

        /// Sets the next row layout to `cols` fixed-width columns (`cols <= 0` restores default).
        static void LayoutRowStatic(float item_height, int item_width, int cols);

        /// Draws a button and returns true on the frame it is clicked.
        static bool Button(const std::string& label);

        /// Draws an unwrapped text label.
        static void Label(const std::string& text);

        /// Draws a text label wrapped to fit its layout bounds.
        static void LabelWrapped(const std::string& text);

        /// Draws a selectable item that toggles `*selected` when clicked.
        static bool Selectable(const std::string& label, bool* selected);

        /// Draws a float slider, snapping `*val` to `step` when changed and `step > 0`.
        static bool SliderFloat(float min, float* val, float max, float step);

        /// Draws an int slider, snapping `*val` to `step` when changed and `step > 1`.
        static bool SliderInt(int min, int* val, int max, int step);

        /// Draws a progress bar, or an interactive slider in `[0, max]` when `modifiable` is true.
        /// @return True when modified (always false when read-only or `value` is null).
        static bool ProgressBar(uint32_t* value, uint32_t max, bool modifiable = false);

        /// Draws a checkbox toggling `*active`; returns true when changed.
        static bool Checkbox(const std::string& label, bool* active);

        /// Draws a radio button reflecting `active`; returns true when clicked.
        static bool RadioButton(const std::string& label, bool active);

        /// Draws a drag/input property for an int value.
        static void PropertyInt(const std::string& name, int min, int* val, int max, float inc_per_pixel);

        /// Draws a drag/input property for a float value.
        static void PropertyFloat(const std::string& name, float min, float* val, float max, float inc_per_pixel);

        /// Draws a color picker modifying `*color` (returns false if null).
        static bool ColorPicker(Color* color);

        /// Draws a combo drop-down box (`max_visible_items <= 0` uses default height).
        static bool Combo(const std::vector<std::string>& items, int* selected, int max_visible_items = 0);

        /// Draws a single-line text input editing `buffer` up to `max_len` bytes.
        static void TextBox(char* buffer, int max_len);

        /// Draws a multiline text input editing `buffer` up to `max_len` bytes.
        static void TextArea(char* buffer, int max_len);

        /// Starts a scrollable group in the next layout cell.
        /// @warning Call `EndGroup()` only if this returns true.
        static bool BeginGroup(const std::string& id, const std::string& title, WindowFlags flags = WindowFlags::Bordered);

        /// Ends the current group.
        static void EndGroup();

        /// Draws a horizontal separator line.
        static void Separator(const Color& color);

        /// Shows a tooltip when the next submitted widget is hovered.
        static void Tooltip(const std::string& text);

        // Theming functions
        static void SetTheme(UITheme theme);
        static void SetElementStyleColor(UIElement element, const Color& color);
    };

}
