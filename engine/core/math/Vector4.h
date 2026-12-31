#ifndef VECTOR4_H
#define VECTOR4_H



/// A 4D vector.
typedef struct Vector4
{
    float x;
    float y;
    float z;
    float w;
} Vector4;





// --- Vector4 operations ---

/// Returns the component-wise sum of `a` and `b`.
Vector4 Vector4Add(Vector4 a, Vector4 b);

/// Returns the component-wise difference `a - b`.
Vector4 Vector4Subtract(Vector4 a, Vector4 b);

/// Returns the component-wise product of `a` and `b`.
Vector4 Vector4Multiply(Vector4 a, Vector4 b);

/// Divides `v` by `s`, returning `(0, 0, 0, 0)` when `s == 0`.
Vector4 Vector4Divide(Vector4 v, float s);

/// Returns a unit-length copy of `v`, or `(0, 0, 0, 0)` if its length is 0.
Vector4 Vector4Normalize(Vector4 v);

/// Returns the dot product of `a` and `b`.
float Vector4Dot(Vector4 a, Vector4 b);

/// Scales `v` by `s`.
Vector4 Vector4Scale(Vector4 v, float s);

/// Returns `-v`.
Vector4 Vector4Negate(Vector4 v);

/// Returns the Euclidean length of `v`.
float Vector4Length(Vector4 v);

/// Linearly interpolates from `start` to `end` by unclamped `t`.
Vector4 Vector4Lerp(Vector4 start, Vector4 end, float t);

/// Returns the Euclidean distance between `a` and `b`.
float Vector4Distance(Vector4 a, Vector4 b);



#endif // VECTOR4_H