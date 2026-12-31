#ifndef VECTOR3_H
#define VECTOR3_H



/// A 3D vector.
typedef struct Vector3
{
    float x;
    float y;
    float z;
} Vector3;





// --- Vector3 operations ---

/// Returns the component-wise sum of `a` and `b`.
Vector3 Vector3Add(Vector3 a, Vector3 b);

/// Returns the component-wise difference `a - b`.
Vector3 Vector3Subtract(Vector3 a, Vector3 b);

/// Returns the cross product `a × b`.
Vector3 Vector3Cross(Vector3 a, Vector3 b);

/// Returns the component-wise product of `a` and `b`.
Vector3 Vector3Multiply(Vector3 a, Vector3 b);

/// Divides `v` by `s`, returning `(0, 0, 0)` when `s == 0`.
Vector3 Vector3Divide(Vector3 v, float s);

/// Returns a unit-length copy of `v`, or `(0, 0, 0)` if its length is 0.
Vector3 Vector3Normalize(Vector3 v);

/// Returns the dot product of `a` and `b`.
float Vector3Dot(Vector3 a, Vector3 b);

/// Scales `v` by `s`.
Vector3 Vector3Scale(Vector3 v, float s);

/// Returns `-v`.
Vector3 Vector3Negate(Vector3 v);

/// Returns the Euclidean length of `v`.
float Vector3Length(Vector3 v);

/// Linearly interpolates from `start` to `end` by unclamped `t`.
Vector3 Vector3Lerp(Vector3 start, Vector3 end, float t);

/// Spherically interpolates direction and linearly interpolates length by unclamped `t`.
/// Falls back to `Vector3Lerp` if either vector has length `< 0.0001` or `|cos(theta)| > 0.9995`.
Vector3 Vector3Slerp(Vector3 start, Vector3 end, float t);

/// Returns the Euclidean distance between `a` and `b`.
float Vector3Distance(Vector3 a, Vector3 b);



#endif // VECTOR3_H