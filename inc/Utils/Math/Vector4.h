//
// Created by Monika on 26.01.2022.
//

#if !defined(SR_ENGINE_VECTOR4_H) && defined(SR_ENGINE_COMMON_PCH_FOR_BASE_CODE)
#define SR_ENGINE_VECTOR4_H

#include <Utils/Math/Mathematics.h>
#include <Utils/Math/Vector3.h>

namespace SR_MATH_NS {
    class Matrix4x4;

    /// @script(Vector4<Unit>)
    template<typename T> struct Vector4 {
    public:
        using ValueType = T;
        static inline constexpr SizeType Dimensions() { return 4; }

        union {
            struct {
                T x;
                T y;
                T z;
                T w;
            };

            struct {
                T r;
                T g;
                T b;
                T a;
            };

            T coord[4] = { 0 };
        };
    public:
        Vector4();
        Vector4(T scalar);
        /// @script
        Vector4(T _x, T _y, T _z, T _w);
        /// @script
        Vector4(const Vector3<T>& v, T w);

    public:
        /// @script
        SR_NODISCARD Vector4 Normalize() const;

        const T& operator[](int32_t axis) const;
        T& operator[](int32_t axis);

        /// @script
        bool operator==(const Vector4& v) const;
        bool operator!=(const Vector4& v) const;

        /// @script
        template<typename U> Vector4& operator*=(U p_scalar);
        /// @script
        template<typename U> Vector4& operator/=(U p_scalar);
        /// @script
        template<typename U> Vector4& operator*=(const Vector4<U>& p_v);
        /// @script
        template<typename U> Vector4 operator-(const Vector4<U> &p_v) const;
        /// @script
        template<typename U> Vector4& operator/=(const Vector4<U>& p_v);
        template<typename U> Vector4 &operator%=(const Vector4<U> &p_v);
        /// @script
        template<typename U> Vector4 operator/(const U& v) const;
        /// @script
        template<typename U> Vector4 operator*(const Vector4<U> &p_v) const;
        /// @script
        template<typename U> Vector4 operator+(const Vector4<U>& v) const;

        SR_NODISCARD Vector4 Cross(const Vector4& v) const;
        /// @script
        SR_NODISCARD Vector4 Round() const;
        /// @script
        SR_NODISCARD T SqrMagnitude() const;

        /// @script
        static Vector4<T> UnitX();
        /// @script
        static Vector4<T> UnitY();
        /// @script
        static Vector4<T> UnitZ();
        /// @script
        static Vector4<T> UnitW();

        /// @script
        Vector4 operator-() const;

        /// @script
        template<typename U> Vector4 operator*(U p_scalar) const;

        /// @script
        SR_NODISCARD Vector3<T> XYZ() const noexcept;
        /// @script
        SR_NODISCARD Vector2<T> XY() const noexcept;

        /// @script
        SR_NODISCARD T Dot3(const Vector3<T>& v) const;

        template<typename U> SR_NODISCARD Vector4<U> SR_FASTCALL Cast() const noexcept;

        SR_NODISCARD Unit DistanceToPlane(const SR_MATH_NS::FVector3& point) const;

        /// @script
        SR_NODISCARD bool IsFinite() const noexcept;

        /// @script
        SR_NODISCARD T Dot(const Vector4<T>& v) const;

        /// @script
        SR_NODISCARD T Length() const;

        template<typename U, typename Y> SR_NODISCARD Vector4 Clamp(U _max, Y _min) const;
    };

    class SR_COMMON_DLL_API FColor {
    public:
        union {
            struct {
                Unit x;
                Unit y;
                Unit z;
                Unit w;
            };

            struct {
                Unit r;
                Unit g;
                Unit b;
                Unit a;
            };

            Unit coord[4] = { 0 };
        };
    public:
        FColor();
        FColor(Unit scalar);
        FColor(const Vector4<Unit>& v);
        FColor(const FColor& color);
        FColor(FColor&& color);
        FColor(double_t _x, double_t _y, double_t _z, double_t _w = 1.0);
        /// @script
        FColor(float_t _x, float_t _y, float_t _z, float_t _w = 1.f);
        FColor(int32_t _x, int32_t _y, int32_t _z, int32_t _w = 1);

        /// @script
        SR_NODISCARD FVector3 RGB() const noexcept;

        FColor& operator=(const FColor& color);
        FColor& operator=(FColor&& color);

        /// @script
        bool operator==(const FColor& v) const;
        bool operator!=(const FColor& v) const;

        /// @script
        FColor& operator*=(Unit p_scalar);
        /// @script
        FColor& operator/=(Unit p_scalar);
        /// @script
        FColor& operator*=(const FColor& p_v);
        /// @script
        FColor operator-(const FColor &p_v) const;
        /// @script
        FColor& operator/=(const FColor& p_v);
        FColor &operator%=(const FColor &p_v);
        /// @script
        FColor operator/(const Unit& v) const;
        /// @script
        FColor operator*(const FColor &p_v) const;
        /// @script
        FColor operator/(const FColor& v) const;
        /// @script
        FColor operator+(const FColor& v) const;

        /// @script
        SR_NODISCARD float_t RelativeLuminance() const;

        /// @script
        static FColor HSVtoRGB(float h, float s, float v);
        static FColor RGBFromHash(SRHashType hash);
        static FColor PrettyRGBFromString(StringView str);

        /// @script
        static FColor Red();
        /// @script
        static FColor Green();
        /// @script
        static FColor Blue();
        /// @script
        static FColor White();
        /// @script
        static FColor Black();
        /// @script
        static FColor Yellow();
        /// @script
        static FColor Cyan();
        /// @script
        static FColor Magenta();
        /// @script
        static FColor Alpha();
    };

    /// Returns nullptr if there is no CSS color with such name hash
    SR_NODISCARD const FColor* FindNamedColor(SRHashType nameHash);

    typedef Vector4<Unit>     FVector4;
    typedef Vector4<int32_t>  IVector4;
    typedef Vector4<uint32_t> UVector4;
    typedef Vector4<bool>     BVector4;

    SR_INLINE static const FVector4 InfinityFV4 = FVector4 { UnitMAX, UnitMAX, UnitMAX, UnitMAX };

    struct SR_COMMON_DLL_API Ray {
        Ray();
        ~Ray();

        Ray(const SR_MATH_NS::FVector3& origin, const SR_MATH_NS::FVector3& direction)
            : origin(origin)
            , direction(direction)
        { }

        SR_NODISCARD SR_MATH_NS::FVector3 GetPoint(Unit distance) const noexcept;

        SR_NODISCARD Unit IntersectPlaneDistance(const SR_MATH_NS::FVector4& plane) const;
        SR_NODISCARD SR_MATH_NS::FVector3 RotationVector(const SR_MATH_NS::FVector4& plan, const SR_MATH_NS::FVector3& position) const noexcept;
        SR_NODISCARD Unit ComputeAngleOnPlan(const SR_MATH_NS::FVector4& plan, const SR_MATH_NS::FVector3& position, const SR_MATH_NS::FVector3& sourceRotationVector) const noexcept;

        SR_NODISCARD SR_MATH_NS::FVector3 IntersectPlane(const SR_MATH_NS::FVector4& plan) const noexcept;
        SR_NODISCARD SR_MATH_NS::FVector3 Origin3D() const;
        SR_NODISCARD SR_MATH_NS::FVector3 Direction3D() const;

        FVector3 origin;
        FVector3 direction;
    };

    SR_COMMON_DLL_API FColor KelvinToRGB(float_t K);
    SR_COMMON_DLL_API FColor Mix(const FColor& color1, const FColor& color2, float_t factor);
    SR_COMMON_DLL_API FVector4 BuildPlan(const FVector3& point, const FVector3& normal);
    SR_COMMON_DLL_API FVector4 BuildPlan(const FVector4& point, const FVector4& p_normal);
    SR_COMMON_DLL_API uint32_t RGBToHEX(const IVector3& color);
    SR_COMMON_DLL_API uint32_t BGRToHEX(const IVector3& color);
    SR_COMMON_DLL_API IVector3 HEXToRGB(uint32_t hex);
    SR_COMMON_DLL_API IVector3 HEXToBGR(uint32_t hex);

    struct SR_COMMON_DLL_API Plane {
        FVector3 normal;
        Unit distance = 0.f;

        Plane() = default;

        Plane(const FVector3& normal, Unit d)
            : normal(normal)
            , distance(d)
        { }

        Plane(FVector3 inNormal, FVector3 inPoint) {
            normal = inNormal.Normalize();
            distance = -FVector3::Dot(normal, inPoint);
        }

        bool Raycast(Ray ray, float& enter) {
            float_t a = FVector3::Dot(ray.direction, normal);
            float_t num = -FVector3::Dot(ray.origin, normal) - distance;
            if (SR_MATH_NS::Approximately(a, 0.0f)) {
                enter = 0.0f;
                return false;
            }
            enter = num / a;
            return static_cast<double_t>(enter) > 0.0;
        }
    };

    /// =========================================== IMPLEMENTATION =====================================================

#if 1
    template<typename T> Vector4<T>::Vector4() {
        x = y = z = w = 0;
    }

    template<typename T> Vector4<T>::Vector4(T scalar) {
        x = y = z = w = scalar;
    }

    template<typename T> Vector4<T>::Vector4(T _x, T _y, T _z, T _w)
        : x(_x)
        , y(_y)
        , z(_z)
        , w(_w)
    { }

    template<typename T> Vector4<T>::Vector4(const Vector3<T>& v, T w)
        : x(v.x)
        , y(v.y)
        , z(v.z)
        , w(w)
    { }

    template<typename T> SR_NODISCARD Vector4<T> Vector4<T>::Normalize() const {
        const T length = Length();
        return (*this) * (static_cast<T>(1) / (length > SR_FLT_EPSILON ? length : SR_FLT_EPSILON));
    }

    template<typename T> const T& Vector4<T>::operator[](int32_t axis) const {
        return coord[axis];
    }

    template<typename T> T& Vector4<T>::operator[](int32_t axis) {
        return coord[axis];
    }

    template<typename T> bool Vector4<T>::operator==(const Vector4<T>& v) const {
        return SR_EQUALS(x, v.x) && SR_EQUALS(y, v.y) && SR_EQUALS(z, v.z) && SR_EQUALS(w, v.w);
    }

    template<typename T> bool Vector4<T>::operator!=(const Vector4<T>& v) const {
        return !(*this == v);
    }

    template<typename T> template<typename U> Vector4<T>& Vector4<T>::operator*=(U p_scalar) {
        x *= p_scalar;
        y *= p_scalar;
        z *= p_scalar;
        w *= p_scalar;
        return *this;
    }

    template<typename T> template<typename U> Vector4<T>& Vector4<T>::operator/=(U p_scalar) {
        x /= p_scalar;
        y /= p_scalar;
        z /= p_scalar;
        w /= p_scalar;
        return *this;
    }

    template<typename T> template<typename U> Vector4<T>& Vector4<T>::operator*=(const Vector4<U>& p_v) {
        x *= p_v.x;
        y *= p_v.y;
        z *= p_v.z;
        w *= p_v.w;
        return *this;
    }

    template<typename T> template<typename U> Vector4<T> Vector4<T>::operator-(const Vector4<U> &p_v) const {
        return Vector4(x - p_v.x, y - p_v.y, z - p_v.z, w - p_v.w);
    }

    template<typename T> template<typename U> Vector4<T>& Vector4<T>::operator/=(const Vector4<U>& p_v) {
        x /= p_v.x;
        y /= p_v.y;
        z /= p_v.z;
        w /= p_v.w;
        return *this;
    }

    template<typename T> template<typename U> Vector4<T>& Vector4<T>::operator%=(const Vector4<U>& p_v) {
        x %= p_v.x;
        y %= p_v.y;
        z %= p_v.z;
        w %= p_v.w;
        return *this;
    }

    template<typename T> template<typename U> Vector4<T> Vector4<T>::operator/(const U& v) const {
        return Vector4(x / v, y / v, z / v, w / v);
    }

    template<typename T> template<typename U> Vector4<T> Vector4<T>::operator*(const Vector4<U> &p_v) const {
        return Vector4(x * p_v.x, y * p_v.y, z * p_v.z, w * p_v.w);
    }

    template<typename T> template<typename U> Vector4<T> Vector4<T>::operator+(const Vector4<U>& v) const {
        return Vector4(x + v.x, y + v.y, z + v.z, w + v.w);
    }

    template<typename T> SR_NODISCARD Vector4<T> Vector4<T>::Round() const {
        return Vector4(
            static_cast<T>(std::round(x)),
            static_cast<T>(std::round(y)),
            static_cast<T>(std::round(z)),
            static_cast<T>(std::round(w))
        );
    }

    template<typename T> SR_NODISCARD Vector4<T> Vector4<T>::Cross(const Vector4& v) const {
        Vector4 res;
        res.x = y * v.z - z * v.y;
        res.y = z * v.x - x * v.z;
        res.z = x * v.y - y * v.x;
        res.w = 0.f;
        return res;
    }

    template<typename T> SR_NODISCARD T Vector4<T>::SqrMagnitude() const { return x * x + y * y + z * z + w * w; }

    template<typename T> Vector4<T> Vector4<T>::UnitX() { return Vector4(static_cast<T>(1), static_cast<T>(0), static_cast<T>(0), static_cast<T>(0)); }
    template<typename T> Vector4<T> Vector4<T>::UnitY() { return Vector4(static_cast<T>(0), static_cast<T>(1), static_cast<T>(0), static_cast<T>(0)); }
    template<typename T> Vector4<T> Vector4<T>::UnitZ() { return Vector4(static_cast<T>(0), static_cast<T>(0), static_cast<T>(1), static_cast<T>(0)); }
    template<typename T> Vector4<T> Vector4<T>::UnitW() { return Vector4(static_cast<T>(0), static_cast<T>(0), static_cast<T>(0), static_cast<T>(1)); }

    template<typename T> Vector4<T> Vector4<T>::operator-() const { return Vector4(-x, -y, -z, -w); }

    template<typename T> template<typename U> Vector4<T> Vector4<T>::operator*(U p_scalar) const {
        return Vector4(x * p_scalar, y * p_scalar, z * p_scalar, w * p_scalar);
    }

    template<typename T> SR_NODISCARD Vector3<T> Vector4<T>::XYZ() const noexcept { return Vector3<T>(x, y, z); }
    template<typename T> SR_NODISCARD Vector2<T> Vector4<T>::XY() const noexcept { return Vector2<T>(x, y); }

    template<typename T> SR_NODISCARD T Vector4<T>::Dot3(const Vector3<T>& v) const {
        return (x * v.x) + (y * v.y) + (z * v.z);
    }

    template<typename T> template<typename U> SR_NODISCARD Vector4<U> SR_FASTCALL Vector4<T>::Cast() const noexcept { return Vector4<U>(
        static_cast<U>(x),
            static_cast<U>(y),
            static_cast<U>(z),
            static_cast<U>(w)
        );
    }

    template<typename T> Unit Vector4<T>::DistanceToPlane(const SR_MATH_NS::FVector3& point) const {
        return Dot3(point) + w;
    }

    template<typename T> SR_NODISCARD bool Vector4<T>::IsFinite() const noexcept {
        /// если будет inf или nan, то вернет false
        return std::isfinite(x) && std::isfinite(y) && std::isfinite(z);
    }

    template<typename T> SR_NODISCARD T Vector4<T>::Dot(const Vector4<T>& v) const
    {
        return (x * v.x) + (y * v.y) + (z * v.z) + (w * v.w);
    }

    template<typename T> SR_NODISCARD T Vector4<T>::Length() const {
        return static_cast<T>(sqrt(x * x + y * y + z * z + w * w));
    }

    template<typename T> template<typename U, typename Y> SR_NODISCARD Vector4<T> Vector4<T>::Clamp(U _max, Y _min) const {
        return Vector4(
            SR_CLAMP(x, static_cast<T>(_min), static_cast<T>(_max)),
            SR_CLAMP(y, static_cast<T>(_min), static_cast<T>(_max)),
            SR_CLAMP(z, static_cast<T>(_min), static_cast<T>(_max)),
            SR_CLAMP(w, static_cast<T>(_min), static_cast<T>(_max))
        );
    }
#endif
}

#endif //SR_ENGINE_VECTOR4_H
