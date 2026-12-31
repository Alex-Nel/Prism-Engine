#pragma once

#include "PrismAPI.hpp"
#include "core/Image.hpp"
#include <string>
#include <cstdint>



namespace Prism
{

    /// Static platform utility wrappers for timing, clipboard, window state, and mouse capture.
    class PRISM_API Platform
    {
    public:
        // Prevent accidental instantiation
        Platform() = delete;


        // --- Time ---

        /// Returns high-resolution elapsed time since platform startup in seconds.
        static double GetTime();


        // --- Window & Mouse Management ---

        /// Enables or disables relative mouse mode (locks and hides the cursor).
        static void SetRelativeMouseMode(bool enabled);

        /// Warps the mouse cursor to the center of the active window.
        static void WarpMouseToMiddle();

        /// Copies UTF-8 text to the system clipboard.
        static bool SetClipboardText(const std::string& text);

        /// Returns UTF-8 text from the system clipboard (empty string on failure).
        static std::string GetClipboardText();

        /// Returns the active window width in pixels (or viewport width in hosted mode).
        static int GetWindowWidth();

        /// Returns the active window height in pixels (or viewport height in hosted mode).
        static int GetWindowHeight();

        /// Returns whether the active window is currently minimized.
        static bool IsWindowMinimized();

        /// Loads an image file (top-down, unflipped) and sets it as the window icon.
        static bool SetWindowIcon(const std::string& filepath);

        /// Sets the window icon from an `Image` (returns false if pixels are null or dimensions are non-positive).
        static bool SetWindowIcon(const Image& image);

        /// Sets the window icon from raw pixel data.
        static bool SetWindowIcon(const void* pixels, uint32_t width, uint32_t height, uint32_t channels = 4);

    private:
        /// Returns the opaque active backend window pointer.
        static void* GetActiveWindow();
    };
}