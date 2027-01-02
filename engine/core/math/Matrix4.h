#ifndef MATRIX4_H
#define MATRIX4_H

#include "Vector3.h"
#include "Vector4.h"
#include "Quaternion.h"



/// Column-major 4x4 matrix (`m<row><col>`, stored column by column).
typedef struct Matrix4
{
    float m00, m10, m20, m30;
    float m01, m11, m21, m31;
    float m02, m12, m22, m32;
    float m03, m13, m23, m33;
} Matrix4;





// --- Matrix4 operations ---

/// Returns the 4x4 identity matrix.
Matrix4 Matrix4Identity();

/// Returns the matrix product `A * B`.
Matrix4 Matrix4Multiply(Matrix4 A, Matrix4 B);

/// Builds a right-handed perspective projection matrix (+Y up, clip-space Z in [0, 1]).
/// @param fovRadians Vertical field of view in radians.
Matrix4 Matrix4Perspective(float fovRadians, float aspect, float nearZ, float farZ);

/// Builds a rotation matrix from a unit quaternion.
Matrix4 Matrix4FromQuaternion(Quaternion q);

/// Builds a TRS transform matrix (`Translate * Rotate * Scale`).
Matrix4 Matrix4CreateTransform(Vector3 position, Quaternion rotation, Vector3 scale);

/// Builds a camera view matrix from world position and unit orientation quaternion.
Matrix4 Matrix4CreateView(Vector3 position, Quaternion rotation);

/// Returns the transpose of `m`.
Matrix4 Matrix4Transpose(Matrix4 m);

/// Builds a right-handed view matrix looking from `eye` toward `target`.
Matrix4 Matrix4LookAt(Vector3 eye, Vector3 target, Vector3 up);

/// Builds a right-handed orthographic projection matrix (+Y up, clip-space Z in [0, 1]).
Matrix4 Matrix4Ortho(float left, float right, float bottom, float top, float nearZ, float farZ);

/// Returns the inverse of `m`, or the identity matrix if the determinant is exactly 0.
Matrix4 Matrix4Inverse(Matrix4 m);

/// Builds a translation matrix.
Matrix4 Matrix4Translate(Vector3 t);

/// Builds a scaling matrix.
Matrix4 Matrix4Scale(Vector3 s);

/// Builds a right-handed rotation matrix around the +X axis by `r` radians.
Matrix4 Matrix4RotateX(float r);

/// Builds a right-handed rotation matrix around the +Y axis by `r` radians.
Matrix4 Matrix4RotateY(float r);

/// Builds a right-handed rotation matrix around the +Z axis by `r` radians.
Matrix4 Matrix4RotateZ(float r);

/// Transforms point `v` (`w = 1`) by `m`, discarding the resulting `w` (no perspective divide).
Vector3 Matrix4MultiplyVector3(Matrix4 m, Vector3 v);

/// Multiplies `m` by column vector `v`.
Vector4 Matrix4MultiplyVector4(Matrix4 m, Vector4 v);

/// Extracts a normalized rotation quaternion from `m`, stripping axis scale.
/// @note Assumes a right-handed orthogonal upper-left 3x3 basis (no reflection or shear handling).
Quaternion QuaternionFromMatrix(Matrix4 m);

/// Copies `m` into `out` as 16 floats in column-major order.
void Matrix4ToArray(Matrix4 m, float out[16]);



#endif // MATRIX4_H