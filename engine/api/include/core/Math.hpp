#pragma once

#include "PrismAPI.hpp"



namespace Prism
{

    // ==========================================
    // Vector2 Wrapper
    // ==========================================

    /// 2D floating-point vector (defaults to zero).
    struct PRISM_API Vector2
    {
        float x, y;

        Vector2() : x(0.0f), y(0.0f) {}
        Vector2(float _x, float _y) : x(_x), y(_y) {}



        // --- Operator overloads ---

        inline Vector2 operator+(const Vector2& b) const { return Vector2(x + b.x, y + b.y); }
        inline Vector2 operator-(const Vector2& b) const { return Vector2(x - b.x, y - b.y); }
        inline Vector2 operator*(const Vector2& b) const { return Vector2(x * b.x, y * b.y); }
        inline Vector2 operator*(float s) const { return Vector2(x * s, y * s); }
        inline Vector2 operator/(float s) const { return (s == 0.0f) ? Vector2() : Vector2(x / s, y / s); }
        
        inline Vector2& operator+=(const Vector2& b) { x += b.x; y += b.y; return *this; }
        inline Vector2& operator-=(const Vector2& b) { x -= b.x; y -= b.y; return *this; }
        inline Vector2& operator*=(const Vector2& b) { x *= b.x; y *= b.y; return *this; }
        inline Vector2& operator*=(float s) { x *= s; y *= s; return *this; }
        inline Vector2& operator/=(float s) {
            if (s == 0.0f) { x = 0.0f; y = 0.0f; }
            else { x /= s; y /= s; }
            return *this;
        }



        // --- Non operator functions ---

        void Normalize();
        Vector2 Normalized() const;

        static float Dot(const Vector2& a, const Vector2& b);
        /// Returns the 2D perp-dot / determinant scalar (`a.x * b.y - a.y * b.x`).
        static float Cross(const Vector2& a, const Vector2& b);
        static Vector2 Negate(const Vector2& v);
        static float Length(const Vector2& v);
        static Vector2 Lerp(const Vector2& start, const Vector2& end, float t);
        /// Spherically interpolates direction and linearly interpolates length by unclamped `t`.
        static Vector2 Slerp(const Vector2& start, const Vector2& end, float t);
        static float Distance(const Vector2& a, const Vector2& b);
    };



    // ==========================================
    // Vector3 Wrapper
    // ==========================================

    /// 3D floating-point vector (defaults to zero).
    struct PRISM_API Vector3
    {
        float x, y, z;

        Vector3() : x(0.0f), y(0.0f), z(0.0f) {}
        Vector3(float _x, float _y, float _z) : x(_x), y(_y), z(_z) {}



        // --- Operator overloads ---
        
        inline Vector3 operator+(const Vector3& b) const { return Vector3(x + b.x, y + b.y, z + b.z); }
        inline Vector3 operator-(const Vector3& b) const { return Vector3(x - b.x, y - b.y, z - b.z); }
        inline Vector3 operator*(const Vector3& b) const { return Vector3(x * b.x, y * b.y, z * b.z); }
        inline Vector3 operator*(float s) const { return Vector3(x * s, y * s, z * s); }
        inline Vector3 operator/(float s) const { return (s == 0.0f) ? Vector3() : Vector3(x / s, y / s, z / s); }
        
        inline Vector3& operator+=(const Vector3& b) { x += b.x; y += b.y; z += b.z; return *this; }
        inline Vector3& operator-=(const Vector3& b) { x -= b.x; y -= b.y; z -= b.z; return *this; }
        inline Vector3& operator*=(const Vector3& b) { x *= b.x; y *= b.y; z *= b.z; return *this; }
        inline Vector3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
        inline Vector3& operator/=(float s) {
            if (s == 0.0f) { x = 0.0f; y = 0.0f; z = 0.0f; }
            else { x /= s; y /= s; z /= s; }
            return *this;
        }


        
        // --- Non operator functions ---
        
        void Normalize();
        Vector3 Normalized() const;

        static float Dot(const Vector3& a, const Vector3& b);
        static Vector3 Cross(const Vector3& a, const Vector3& b);
        static Vector3 Negate(const Vector3& v);
        static float Length(const Vector3& v);
        static Vector3 Lerp(const Vector3& start, const Vector3& end, float t);
        /// Spherically interpolates direction and linearly interpolates length by unclamped `t`.
        static Vector3 Slerp(const Vector3& start, const Vector3& end, float t);
        static float Distance(const Vector3& a, const Vector3& b);
    };



    // ==========================================
    // Vector4 Wrapper
    // ==========================================

    /// 4D floating-point vector (defaults to zero).
    struct PRISM_API Vector4
    {
        float x, y, z, w;

        Vector4() : x(0.0f), y(0.0f), z(0.0f), w(0.0f) {}
        Vector4(float _x, float _y, float _z, float _w) : x(_x), y(_y), z(_z), w(_w) {}



        // --- Operator overloads ---
        
        inline Vector4 operator+(const Vector4& b) const { return Vector4(x + b.x, y + b.y, z + b.z, w + b.w); }
        inline Vector4 operator-(const Vector4& b) const { return Vector4(x - b.x, y - b.y, z - b.z, w - b.w); }
        inline Vector4 operator*(const Vector4& b) const { return Vector4(x * b.x, y * b.y, z * b.z, w * b.w); }
        inline Vector4 operator*(float s) const { return Vector4(x * s, y * s, z * s, w * s); }
        inline Vector4 operator/(float s) const { return (s == 0.0f) ? Vector4() : Vector4(x / s, y / s, z / s, w / s); }
        
        inline Vector4& operator+=(const Vector4& b) { x += b.x; y += b.y; z += b.z; w += b.w; return *this; }
        inline Vector4& operator-=(const Vector4& b) { x -= b.x; y -= b.y; z -= b.z; w -= b.w; return *this; }
        inline Vector4& operator*=(const Vector4& b) { x *= b.x; y *= b.y; z *= b.z; w *= b.w; return *this; }
        inline Vector4& operator*=(float s) { x *= s; y *= s; z *= s; w *= s; return *this; }
        inline Vector4& operator/=(float s) {
            if (s == 0.0f) { x = 0.0f; y = 0.0f; z = 0.0f; w = 0.0f; }
            else { x /= s; y /= s; z /= s; w /= s; }
            return *this;
        }


        
        // --- Non operator functions ---
        
        void Normalize();
        Vector4 Normalized() const;

        static float Dot(const Vector4& a, const Vector4& b);
        static Vector4 Negate(const Vector4& v);
        static float Length(const Vector4& v);
        static Vector4 Lerp(const Vector4& start, const Vector4& end, float t);
        static float Distance(const Vector4& a, const Vector4& b);
    };


    
    // ==========================================
    // Quaternion Wrapper
    // ==========================================

    /// Rotation quaternion (defaults to identity `{0, 0, 0, 1}`).
    struct PRISM_API Quaternion
    {
        float x, y, z, w;

        Quaternion() : x(0.0f), y(0.0f), z(0.0f), w(1.0f) {}
        Quaternion(float _x, float _y, float _z, float _w) : x(_x), y(_y), z(_z), w(_w) {}


        // --- Operator overloads ---

        Quaternion operator*(const Quaternion& b) const;
        Vector3 operator*(const Vector3& v) const;

        void Normalize();
        Quaternion Normalized() const;
        void Inverse();
        Quaternion Inversed() const;
        /// Extracts pitch in radians from this unit quaternion.
        float GetPitch() const;
        /// Extracts yaw in radians from this unit quaternion.
        float GetYaw() const;
        /// Extracts roll in radians from this unit quaternion.
        float GetRoll() const;
        /// Converts this unit quaternion to Euler angles `(pitch, yaw, roll)` in radians.
        Vector3 ToEuler() const;


        
        // --- Class static functions ---
        
        static Quaternion Identity();
        /// Builds a quaternion from Euler angles in radians (pitch around X, yaw around Y, roll around Z).
        /// @note Axis convention does not match `ToEuler()`.
        static Quaternion FromEuler(float pitch, float yaw, float roll);
        /// Builds a quaternion from Euler angles `(pitch, yaw, roll)` in radians.
        /// @note Axis convention does not match `ToEuler()`.
        static Quaternion FromEuler(const Vector3& euler);
        /// Builds a quaternion rotating `angle` radians around axis `(ax, ay, az)` (normalized internally).
        static Quaternion FromAxisAngle(float ax, float ay, float az, float angle);
        /// Builds a quaternion rotating `angle` radians around `axis` (normalized internally).
        static Quaternion FromAxisAngle(const Vector3& axis, float angle);
        /// Normalized linear interpolation (nlerp) between `q1` and `q2` along the shortest arc at parameter `t`.
        static Quaternion Lerp(const Quaternion& q1, const Quaternion& q2, float t);
        /// Spherical linear interpolation between unit quaternions `q1` and `q2` at parameter `t`.
        static Quaternion Slerp(const Quaternion& q1, const Quaternion& q2, float t);
    };



    // ==========================================
    // MATRIX 4 WRAPPER
    // ==========================================

    /// 4x4 transform/projection matrix stored row-major by member name (`m<row><col>`, 0-indexed).
    /// Converted to/from the column-major core matrix across API calls.
    struct PRISM_API Matrix4
    {
        // Each source line below is one matrix row (m03 / m13 / m23 are translation).
        float m00, m01, m02, m03;
        float m10, m11, m12, m13;
        float m20, m21, m22, m23;
        float m30, m31, m32, m33;

        Matrix4() : m00(1.0f), m01(0.0f), m02(0.0f), m03(0.0f),
                    m10(0.0f), m11(1.0f), m12(0.0f), m13(0.0f),
                    m20(0.0f), m21(0.0f), m22(1.0f), m23(0.0f),
                    m30(0.0f), m31(0.0f), m32(0.0f), m33(1.0f) {}



        // --- Operator overloads ---

        Matrix4 operator*(const Matrix4& b) const;
        Matrix4& operator*=(const Matrix4& b);
        /// Transforms point `v` (`w = 1`), discarding the resulting `w` (no perspective divide).
        Vector3 operator*(const Vector3& v) const;
        Vector4 operator*(const Vector4& v) const;



        // --- Non operator functions ---
        
        void Transpose();
        Matrix4 Transposed() const;
        /// Inverts in place (becomes identity if determinant is exactly 0).
        void Inverse();
        /// Returns the inverse (identity if determinant is exactly 0).
        Matrix4 Inversed() const;
        /// Extracts a normalized rotation quaternion, stripping axis scale.
        /// @note Assumes a right-handed orthogonal upper-left 3x3 basis.
        Quaternion ToQuaternion() const;
        /// Copies the matrix into `out` as 16 floats in column-major order.
        void ToArray(float out[16]) const;



        // --- Class static functions ---
        
        static Matrix4 Identity();
        static Matrix4 Translate(const Vector3& t);
        static Matrix4 Scale(const Vector3& s);
        /// Builds a right-handed rotation matrix around +X by `r` radians.
        static Matrix4 RotateX(float r);
        /// Builds a right-handed rotation matrix around +Y by `r` radians.
        static Matrix4 RotateY(float r);
        /// Builds a right-handed rotation matrix around +Z by `r` radians.
        static Matrix4 RotateZ(float r);
        /// Builds a rotation matrix from a unit quaternion.
        static Matrix4 FromQuaternion(const Quaternion& q);
        /// Builds a TRS matrix (`Translate * Rotate * Scale`).
        static Matrix4 CreateTransform(const Vector3& pos, const Quaternion& rot, const Vector3& scale);
        static Matrix4 CreateView(const Vector3& pos, const Quaternion& rot);
        /// Builds a right-handed view matrix looking from `eye` toward `target`.
        static Matrix4 LookAt(const Vector3& eye, const Vector3& target, const Vector3& up);
        /// Builds a right-handed perspective projection (+Y up, clip Z in `[0, 1]`).
        static Matrix4 Perspective(float fovRadians, float aspect, float nearZ, float farZ);
        /// Builds a right-handed orthographic projection (+Y up, clip Z in `[0, 1]`).
        static Matrix4 Ortho(float left, float right, float bottom, float top, float nearZ, float farZ);
    };
}