#ifndef CORE_INPUT_H
#define CORE_INPUT_H

#include <stdbool.h>
#include <stdint.h>
#include "event_core.h"



/// Zeroes all keyboard, mouse button, position, and delta input state.
void Input_Init();

/// Updates tracked input state from a single platform event (no-op if NULL).
/// @note Out-of-range key/button values are ignored. Clears all held keys and buttons on `EVENT_WINDOW_FOCUS_LOST`; ignores horizontal scroll (`delta_x`).
void Input_ProcessEvent(const Event* event);

/// Advances frame input state by copying current to previous, clearing consumed buttons, and resetting deltas.
/// Call once at the end of the main loop.
void Input_Update();

/// Marks a mouse button as consumed for the rest of the frame so button queries return false.
/// No-op if `button` is out of range. Cleared on the next `Input_Update`.
void Input_ConsumeMouseButton(MouseButton button);



// Keyboard State functions

/// Returns whether a key is currently held down (false if out of range).
bool Input_IsKeyDown(KeyCode key);
/// Returns whether a key transitioned from up to down this frame (false if out of range).
bool Input_IsKeyPressed(KeyCode key);
/// Returns whether a key transitioned from down to up this frame (false if out of range).
bool Input_IsKeyReleased(KeyCode key);



// Mouse State functions

/// Returns whether a mouse button is currently held down and unconsumed (false if out of range).
bool Input_IsMouseButtonDown(MouseButton button);
/// Returns whether a mouse button transitioned from up to down this frame and is unconsumed (false if out of range).
bool Input_IsMouseButtonPressed(MouseButton button);
/// Returns whether a mouse button transitioned from down to up this frame and is unconsumed (false if out of range).
bool Input_IsMouseButtonReleased(MouseButton button);



// Mouse Position and Button functions

/// Writes the current mouse position into non-NULL output pointers.
void Input_GetMousePosition(float* x, float* y);
/// Writes the accumulated mouse movement delta since the last `Input_Update` into non-NULL output pointers.
void Input_GetMouseDelta(float* dx, float* dy);
/// Returns the accumulated horizontal mouse movement delta since the last `Input_Update`.
float Input_GetMouseDeltaX();
/// Returns the accumulated vertical mouse movement delta since the last `Input_Update`.
float Input_GetMouseDeltaY();
/// Returns the accumulated vertical mouse wheel scroll delta since the last `Input_Update`.
float Input_GetMouseScrollDelta();



#endif // CORE_INPUT_H