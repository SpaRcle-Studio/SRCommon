//
// Created by Nikita on 01.03.2021.
//

#ifndef SR_ENGINE_QUATERNION_H
#define SR_ENGINE_QUATERNION_H

#include <Utils/Math/Mathematics.h>

namespace SR_MATH_NS {
    template<typename T> struct Vector3;
    template<typename T> struct Vector4;

    class Matrix4x4;
    class Matrix3x3;

    class SR_COMMON_DLL_API Quaternion {
        friend Vector3<Unit>;
        using T = Unit;
    public:
        union {
            struct {
                float_t x;
                float_t y;
                float_t z;
                float_t w;
            };
        };
    public:
        /// @script
        SR_NODISCARD Vector4<Unit> Vector() const noexcept;
        SR_NODISCARD Matrix4x4 ToMat4x4() const;
        /// @script
        SR_NODISCARD Vector3<T> EulerAngle() const;
        /// @script
        SR_NODISCARD Quaternion Rotate(const Vector3<T>& dir) const;
        /// @script
        SR_NODISCARD Quaternion Rotate(Unit angleRad, Vector3<Unit> dir) const;

        /// @script
        SR_NODISCARD Quaternion RotateX(Unit angleDeg) const;
        /// @script
        SR_NODISCARD Quaternion RotateY(Unit angleDeg) const;
        /// @script
        SR_NODISCARD Quaternion RotateZ(Unit angleDeg) const;

        /// @script
        SR_NODISCARD Quaternion Conjugate() const;

        SR_NODISCARD T X() const noexcept;
        SR_NODISCARD T Y() const noexcept;
        SR_NODISCARD T Z() const noexcept;
        SR_NODISCARD T W() const noexcept;

        Quaternion();
        Quaternion(const Quaternion &p_q);
        Quaternion(const Vector3<Unit> &p_euler);
        explicit Quaternion(const Matrix4x4& matrix);
        explicit Quaternion(const Matrix3x3& matrix);
        /// @script
        explicit Quaternion(T x, T y, T z, T w);

        static Quaternion WXYZ(Unit w, Unit x, Unit y, Unit z);
        static Quaternion QuatLookAtRH(const Vector3<Unit>& direction, const Vector3<Unit>& up);
        static bool IsEqualUsingDot(Unit dot);
        /// @script
        static Quaternion FromBasis(const Vector3<Unit>& right, const Vector3<Unit>& up, const Vector3<Unit>& forward);
        /// @script
        static Quaternion FromAxisAngle(const Vector3<Unit>& axis, Unit angle);
        static Unit Angle(const Quaternion& a, const Quaternion& b);
        static Unit Dot(const Quaternion& a, const Quaternion& b);
        /// @script
        static Quaternion AngleAxis(float_t angle, const Vector3<float_t>& axis);
        static Quaternion AngleAxis(double_t angle, const Vector3<double_t>& axis);
        /// @script
        static Quaternion FromEuler(const Vector3<Unit>& euler);
        /// @script
        static Quaternion FromEulerAngles(const Vector3<Unit>& euler);
        static bool IsFromToRotationValid(const Vector3<Unit>& from, const Vector3<Unit>& to);
        /// @script
        static Quaternion FromToRotation(const Vector3<Unit>& from, const Vector3<Unit>& to);
        /// @script
        static Quaternion Identity();
        SR_NODISCARD static Quaternion Inverse(const Quaternion& q);

        /// @script
        SR_NODISCARD Unit Dot(const Quaternion& q) const noexcept;

        void ToAxisAngle(Vector3<Unit>& axis, float_t& angle) const;
        /// @script
        SR_NODISCARD Quaternion Inverse() const;
        SR_NODISCARD Quaternion Conjurate() const;

        /// @script
        SR_NODISCARD bool SR_FASTCALL IsEquals(const Quaternion& q, Unit tolerance) const noexcept;

        /// @script
        SR_NODISCARD Quaternion Slerp(const Quaternion& q, Unit t) const;
        SR_NODISCARD static Quaternion Slerp(const Quaternion& a, const Quaternion& b, Unit t);

        /// @script
        SR_NODISCARD Quaternion Nlerp(const Quaternion& q, Unit t) const;
        SR_NODISCARD static Quaternion Nlerp(const Quaternion& a, const Quaternion& b, Unit t);

        /// @script
        SR_NODISCARD static Quaternion LookAt(const Vector3<Unit>& direction);
        /// @script
        SR_NODISCARD static Quaternion LookAt(const Vector3<Unit>& direction, const Vector3<Unit>& up);
        /// @script
        SR_NODISCARD static Quaternion LookRotation(Vector3<Unit> forward, Vector3<Unit> up);

        /// @script
        SR_NODISCARD Quaternion Normalized() const;
        SR_NODISCARD Quaternion Normalize() const;
        SR_NODISCARD Quaternion NormalizeSafe() const;

        /// @script
        SR_NODISCARD Unit Roll() const noexcept;
        /// @script
        SR_NODISCARD Unit Pitch() const noexcept;
        /// @script
        SR_NODISCARD Unit Yaw() const noexcept;

        /// @script
        SR_NODISCARD Unit Magnitude() const noexcept;
        SR_NODISCARD Unit SquaredNorm() const noexcept;

        /// @script
        SR_NODISCARD String ToString() const;

        bool operator!=(const Quaternion& q) const noexcept;
        /// @script
        bool operator==(const Quaternion& q) const noexcept;

        /// @script
        SR_NODISCARD Unit SR_FASTCALL Distance(const Quaternion& q) const;
        /// @script
        SR_NODISCARD Unit SR_FASTCALL Angle(const Quaternion& q) const;

        /// @script
        SR_NODISCARD bool IsFinite() const noexcept;
        /// @script
        SR_NODISCARD bool IsIdentity() const noexcept;
        SR_NODISCARD bool IsSane() const noexcept;

        /// @script
        void operator+=(const Quaternion &p_q);
        /// @script
        void operator-=(const Quaternion &p_q);
        /// @script
        void operator*=(const Quaternion &p_q);
        /// @script
        void operator*=(const Unit& s);
        /// @script
        void operator/=(const Unit& s);
        /// @script
        Quaternion operator+(const Quaternion &q2) const;
        /// @script
        Quaternion operator-(const Quaternion &q2) const;
        /// @script
        Quaternion operator-() const;
        /// @script
        Quaternion operator*(const Unit& s) const;
        /// @script
        Quaternion operator/(const Unit& s) const;
        /// @script
        Vector3<Unit> operator*(const Vector3<Unit> &v) const;
        Vector3<Unit> operator/(const Vector3<Unit> &v) const;
        /// @script
        Quaternion operator*(const Quaternion& q) const;
    };

    inline static const Quaternion InfinityQuaternion = Quaternion { UnitMAX, UnitMAX, UnitMAX, UnitMAX };
}

#endif //SR_ENGINE_QUATERNION_H
