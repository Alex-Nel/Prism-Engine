#pragma once

#include <string>
#include <unordered_map>
#include <vector>
#include <functional>
#include "Math.hpp"
#include "PrismAPI.hpp"



namespace Prism
{
    /// Keyboard key identifiers mapped to the core `KeyCode` enum.
    enum class KeyCode
    {
        UNKNOWN = 0,

        A, B, C, D, E, F, G, H, I,
        J, K, L, M, N, O, P, Q, R,
        S, T, U, V, W, X, Y, Z,
        
        N0, N1, N2, N3, N4, N5, N6, N7, N8, N9,

        ESCAPE,
        F1, F2, F3, F4, F5, F6,
        F7, F8, F9, F10, F11, F12,
        DELETE,

        GRAVE, MINUS, EQUALS, BACKSPACE,

        TAB, LEFTBRACKET, RIGHTBRACKET, BACKSLASH,

        CAPSLOCK, SEMICOLON, APOSTROPHE, ENTER,

        COMMA, PERIOD, SLASH,

        SPACE,

        LEFTSHIFT, RIGHTSHIFT,
        LEFTCTRL, RIGHTCTRL,
        LEFTALT, RIGHTALT,
        
        UPARROW, RIGHTARROW, DOWNARROW, LEFTARROW,
        
        MAX
    };


    /// Mouse button identifiers mapped to the core `MouseButton` enum.
    enum class MouseButton
    {
        LEFT,
        RIGHT,
        MIDDLE,
        MAX
    };

    class Engine;

    /// Static polling and callback API for keyboard and mouse input.
    class PRISM_API Input
    {
    private:
        friend class Engine;
        
        // Maps custom string to a physics key
        static std::unordered_map<std::string, KeyCode> s_ActionMap;

        // Maps a physical key to a list of lambda functions
        static std::unordered_map<KeyCode, std::vector<std::function<void()>>> s_KeyPressedCallbacks;

    public:
        // Prevent accidental instantiation 
        Input() = delete;


        // ==========================================
        // Keyboard State
        // ==========================================

        /// Returns true while `key` is held down.
        static bool IsKeyDown(KeyCode key);
        /// Returns true only on the frame `key` transitions down.
        static bool IsKeyPressed(KeyCode key);
        /// Returns true only on the frame `key` transitions up.
        static bool IsKeyReleased(KeyCode key);



        // ==========================================
        // Mouse Button State
        // ==========================================

        /// Returns true while `button` is held down.
        static bool IsMouseButtonDown(MouseButton button);
        /// Returns true only on the frame `button` transitions down.
        static bool IsMouseButtonPressed(MouseButton button);
        /// Returns true only on the frame `button` transitions up.
        static bool IsMouseButtonReleased(MouseButton button);



        // ==========================================
        // Mouse Movement
        // ==========================================

        /// Returns the current mouse cursor position in window/viewport pixels.
        static Vector2 GetMousePosition();
        /// Returns the mouse cursor movement delta for the current frame in pixels.
        static Vector2 GetMouseDelta();
        static float GetMouseDeltaX();
        static float GetMouseDeltaY();
        static float GetMouseScrollDelta();



        // ==========================================
        // Action Mapping
        // ==========================================

        /// Binds or replaces a named action with `key`.
        static void RegisterAction(const std::string& actionName, KeyCode key);
        /// Returns true if the key bound to `actionName` was pressed this frame (false if unregistered).
        static bool IsActionPressed(const std::string& actionName);
        /// Appends a callback invoked on each frame `key` is pressed.
        static void BindKeyPressed(KeyCode key, std::function<void()> callback);
        /// Invokes all registered key-press callbacks whose keys were pressed this frame.
        static void DispatchCallbacks();

    private:
        /// Clears all registered actions and key-press callbacks.
        static void Clear();
    };
}