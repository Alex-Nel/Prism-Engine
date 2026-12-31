#ifndef QUATERNION_H
#define QUATERNION_H

#include "Vector3.h"



/// Quaternion `(x, y, z, w)` representing a 3D rotation.
typedef struct Quaternion
{
    float x;
    float y;
    float z;
    float w;
} Quaternion;





// --- Quaternion operations ---

/// Normalizes `q`, returning the identity quaternion `(0, 0, 0, 1)` if its length is 0.
Quaternion QuaternionNormalize(Quaternion q);

/// Builds a normalized quaternion from axis `(ax, ay, az)` and `angle` in radians.
/// Normalizes the axis before constructing the rotation; returns identity if the axis length is 0.
Quaternion QuaternionFromAxisAngle(float ax, float ay, float az, float angle);

/// Returns the Hamilton product `a * b` (applies `b` first, then `a`).
Quaternion QuaternionMultiply(Quaternion a, Quaternion b);

/// Rotates vector `v` by `q`.
/// @pre `q` must be unit length.
Vector3 RotateVectorByQuaternion(Vector3 v, Quaternion q);

/// Extracts pitch in radians from a unit quaternion using `asin(2*(w*y - z*x))` (clamped to `[-pi/2, pi/2]`).
float GetPitchFromQuaternion(Quaternion q);

/// Extracts yaw in radians from a unit quaternion using `atan2(2*(w*z + x*y), 1 - 2*(y*y + z*z))`.
float GetYawFromQuaternion(Quaternion q);

/// Extracts roll in radians from a unit quaternion using `atan2(2*(w*x + y*z), 1 - 2*(x*x + y*y))`.
float GetRollFromQuaternion(Quaternion q);

/// Converts a unit quaternion to Euler angles `(pitch, yaw, roll)` in radians.
Vector3 QuaternionToEuler(Quaternion q);

/// Builds a quaternion from Euler angles in radians (pitch around X, yaw around Y, roll around Z).
/// @note Axis convention does not match `QuaternionToEuler` / `Get*FromQuaternion`.
Quaternion QuaternionFromEuler(float pitch, float yaw, float roll);

/// Normalized linear interpolation (nlerp) along the shortest arc by unclamped `t`.
Quaternion QuaternionLerp(Quaternion q1, Quaternion q2, float t);

/// Spherical linear interpolation along the shortest arc by unclamped `t` (falls back to nlerp when `dot >= 0.999`).
/// @pre `q1` and `q2` should be unit length.
Quaternion QuaternionSlerp(Quaternion q1, Quaternion q2, float t);

/// Returns the inverse of `q`, or the identity quaternion if its squared length is 0.
Quaternion QuaternionInverse(Quaternion q);

/// Returns the identity quaternion `(0, 0, 0, 1)`.
Quaternion QuaternionIdentity();



#endif // QUATERNION_H