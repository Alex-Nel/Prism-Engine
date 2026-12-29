#ifndef VECTOR2_H
#define VECTOR2_H



/// A 2D vector.
typedef struct Vector2
{
    float x;
    float y;
} Vector2;





// --- Vector2 operations ---

/// Returns the component-wise sum of `a` and `b`.
Vector2 Vector2Add(Vector2 a, Vector2 b);

/// Returns the component-wise difference `a - b`.
Vector2 Vector2Subtract(Vector2 a, Vector2 b);

/// Returns the 2D perp-dot / determinant scalar (`a.x * b.y - a.y * b.x`).
float Vector2Cross(Vector2 a, Vector2 b);

/// Returns the component-wise product of `a` and `b`.
Vector2 Vector2Multiply(Vector2 a, Vector2 b);

/// Divides `v` by `s`, returning `(0, 0)` when `s == 0`.
Vector2 Vector2Divide(Vector2 v, float s);

/// Returns a unit-length copy of `v`, or `(0, 0)` if its length is 0.
Vector2 Vector2Normalize(Vector2 v);

/// Returns the dot product of `a` and `b`.
float Vector2Dot(Vector2 a, Vector2 b);

/// Scales `v` by `s`.
Vector2 Vector2Scale(Vector2 v, float s);

/// Returns `-v`.
Vector2 Vector2Negate(Vector2 v);

/// Returns the Euclidean length of `v`.
float Vector2Length(Vector2 v);

/// Linearly interpolates from `start` to `end` by unclamped `t`.
Vector2 Vector2Lerp(Vector2 start, Vector2 end, float t);

/// Spherically interpolates direction and linearly interpolates length by unclamped `t`.
/// Falls back to `Vector2Lerp` if either vector has length `< 0.0001` or `|cos(theta)| > 0.9995`.
Vector2 Vector2Slerp(Vector2 start, Vector2 end, float t);

/// Returns the Euclidean distance between `a` and `b`.
float Vector2Distance(Vector2 a, Vector2 b);



#endif // VECTOR2_H