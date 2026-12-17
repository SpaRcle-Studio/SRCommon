//
// Created by Nikita on 11.07.2021.
//

#if !defined(SR_ENGINE_VECTOR2_H) && defined(SR_ENGINE_COMMON_PCH_FOR_BASE_CODE)
#define SR_ENGINE_VECTOR2_H

#include <Utils/Math/Mathematics.h>
#include <Utils/Math/Axis.h>
#include <Utils/Common/StringFormat.h>

namespace SR_MATH_NS {
    /// @script(Vector2<Unit>)
    template<typename T> struct Vector2 {
    public:
        using ValueType = T;
        static inline constexpr SizeType Dimensions() { return 2; }

        union {
            struct {
                T x;
                T y;
            };

            struct {
                T top;
                T bottom;
            };

            T coord[2] = { 0 };
        };

        constexpr SR_FORCE_INLINE Vector2() {
            x = 0;
            y = 0;
        }

        /// @script
        constexpr SR_FORCE_INLINE Vector2(T p_x, T p_y) {
            x = p_x;
            y = p_y;
        }

        constexpr SR_FORCE_INLINE Vector2(T p) {
            x = p;
            y = p;
        }

        /// @script
        static constexpr Vector2<T> Zero() { return Vector2(static_cast<T>(0)); }
        /// @script
        static constexpr Vector2<T> One() { return Vector2(static_cast<T>(1)); }

        template<typename U> SR_NODISCARD Vector2<U> SR_FASTCALL Cast() const noexcept { return Vector2<U>(
                    static_cast<U>(x),
                    static_cast<U>(y)
            );
        }

        SR_NODISCARD Vector2 Singular(const Vector2& segment) const { return Vector2(
                    x > 0 ? x + segment.x : x - segment.x,
                    y > 0 ? y + segment.y : y - segment.y
            );
        }

        SR_NODISCARD Vector2 DeSingular(const Vector2& segment) const { return Vector2(
                    x > 0 ? x - segment.x : x,
                    y > 0 ? y - segment.y : y
            );
        }

        /// @script
        SR_NODISCARD bool IsFinite() const noexcept {
            /// если будет inf или nan, то вернет false
            return std::isfinite(x) && std::isfinite(y);
        }

        /// @script
        SR_NODISCARD T Distance(const Vector2& vec) const noexcept {
            if constexpr (std::is_same_v<T, float_t> || std::is_same_v<T, float>) {
                return static_cast<T>(sqrtf(powf(vec.x - x, 2) + powf(vec.y - y, 2)));
            }
            else {
                return static_cast<T>(sqrt(pow(vec.x - x, 2) + pow(vec.y - y, 2)));
            }
        }

        /// @script
        SR_NODISCARD T Length() const noexcept {
            return Distance(Vector2<T>());
        }

        SR_NODISCARD static Vector2 Lerp(const Vector2& from, const Vector2& to, Unit t) {
            return Vector2(
                static_cast<T>(from.x + (to.x - from.x) * t),
                static_cast<T>(from.y + (to.y - from.y) * t)
            );
        }

        SR_NODISCARD static Vector2 Lerp(const Vector2& from, const Vector2& to, const Vector2& t) {
            return Vector2(
                static_cast<T>(from.x + (to.x - from.x) * static_cast<Unit>(t.x)),
                static_cast<T>(from.y + (to.y - from.y) * static_cast<Unit>(t.y))
            );
        }

        /// @script
        SR_NODISCARD Vector2 Lerp(const Vector2& to, Unit t) const {
            return Lerp(*this, to, t);
        }

        SR_NODISCARD Vector2 Lerp(const Vector2& to, const Vector2& t) const {
            return Lerp(*this, to, t);
        }

        /// @script
        SR_NODISCARD Vector2 Abs() const {
            /// if its unsigned type, then abs is not needed
            if constexpr (std::is_unsigned_v<T>) {
                return *this;
            }
            else {
                return Vector2(static_cast<T>(abs(x)), static_cast<T>(abs(y)));
            }
        }

        SR_NODISCARD Vector2 InverseX() const { return Vector2(static_cast<T>(-x), y); }
        SR_NODISCARD Vector2 InverseY() const { return Vector2(x, static_cast<T>(-y)); }
        /// @script
        SR_NODISCARD Vector2 Inverse() const { return Vector2(static_cast<T>(-x), static_cast<T>(-y)); }

        /// @script
        SR_NODISCARD Vector2 Round() const {
            if constexpr (std::is_same_v<T, float> || std::is_same_v<T, float_t>) {
                return Vector2(static_cast<T>(std::roundf(x)), static_cast<T>(std::roundf(y)));
            }
            else if constexpr (std::is_same_v<T, double> || std::is_same_v<T, double_t>) {
                return Vector2(static_cast<T>(std::round(x)), static_cast<T>(std::round(y)));
            }
            else {
                return *this;
            }
        }

        SR_NODISCARD T Sum() const {
            return x + y;
        }

        SR_NODISCARD Unit Aspect() const {
            if (HasZero()) {
                return static_cast<Unit>(0);
            }
            return static_cast<Unit>(x) / static_cast<Unit>(y);
        }

        SR_NODISCARD Unit AspectInv() const {
            if (HasZero()) {
                return static_cast<Unit>(0);
            }
            return static_cast<Unit>(y) / static_cast<Unit>(x);
        }

        SR_NODISCARD Vector2<int32_t> CastToInt() const noexcept { return Cast<int32_t>(); }
        SR_NODISCARD Vector2<float_t> CastToFloat() const noexcept { return Cast<float_t>(); }
        SR_NODISCARD Vector2<uint32_t> CastToUInt() const noexcept { return Cast<uint32_t>(); }
        SR_NODISCARD Vector2<uint16_t> CastToUSInt() const noexcept { return Cast<uint16_t>(); }

        /// @script
        SR_FORCE_INLINE Vector2 operator-() const { return Vector2(-x, -y); }
        SR_FORCE_INLINE Vector2 operator+() const { return *this; }

        SR_FORCE_INLINE bool operator<=(const Vector2 &p_v) const { return x <= p_v.x && y <= p_v.y; }
        SR_FORCE_INLINE bool operator>=(const Vector2 &p_v) const { return x >= p_v.x && y >= p_v.y; }
        SR_FORCE_INLINE bool operator<(const Vector2 &p_v) const { return x < p_v.x && y < p_v.y; }
        SR_FORCE_INLINE bool operator>(const Vector2 &p_v) const { return x > p_v.x && y > p_v.y; }

        SR_FORCE_INLINE bool operator>(T p_scalar) const { return *this > Vector2<T>(p_scalar); }
        SR_FORCE_INLINE bool operator<(T p_scalar) const { return *this < Vector2<T>(p_scalar); }
        SR_FORCE_INLINE bool operator>=(T p_scalar) const { return *this >= Vector2<T>(p_scalar); }
        SR_FORCE_INLINE bool operator<=(T p_scalar) const { return *this <= Vector2<T>(p_scalar); }
        SR_FORCE_INLINE bool operator==(T p_scalar) const { return *this == Vector2<T>(p_scalar); }
        SR_FORCE_INLINE bool operator!=(T p_scalar) const { return *this != Vector2<T>(p_scalar); }

        /// @script
        template<typename U> SR_FORCE_INLINE Vector2 operator*(const U &scalar) const noexcept {
            return Vector2(x * scalar, y * scalar);
        }

        /// @script
        template<typename U> SR_FORCE_INLINE Vector2 operator+(const Vector2<U> &p_v) const {
            return Vector2(x + p_v.x, y + p_v.y);
        }

        /// @script
        template<typename U> SR_FORCE_INLINE Vector2 operator-(const Vector2<U> &p_v) const {
            return Vector2(x - p_v.x, y - p_v.y);
        }

        /// @script
        template<typename U> SR_FORCE_INLINE Vector2 operator*=(const U& value) {
            this->x *= value;
            this->y *= value;
            return *this;
        }

        /// @script
        template<typename U> SR_FORCE_INLINE Vector2 operator*=(const Vector2<U>& value) {
            this->x *= value.x;
            this->y *= value.y;
            return *this;
        }

        /// @script
        template<typename U> SR_FORCE_INLINE bool operator==(const Vector2<U> &p_v) const {
            return SR_EQUALS(x, p_v.x) && SR_EQUALS(y, p_v.y);
        }

        template<typename U> SR_FORCE_INLINE bool operator!=(const Vector2<U> &p_v) const {
            return !SR_EQUALS(x, p_v.x) || !SR_EQUALS(y, p_v.y);
        }

        /// @script
        template<typename U> SR_FORCE_INLINE Vector2 operator*(const Vector2<U> &p_v) const {
            return Vector2(x * p_v.x, y * p_v.y);
        }

        /// @script
        template<typename U> SR_FORCE_INLINE Vector2 operator/(const Vector2<U> &p_v) const {
            return Vector2(x / p_v.x, y / p_v.y);
        }

        /// @script
        template<typename U> SR_FORCE_INLINE Vector2 operator/(const U &v) const {
            return Vector2(x / v, y / v);
        }

        /// @script
        template<typename U> SR_FORCE_INLINE Vector2 &operator/=(U p_scalar) {
            x /= p_scalar;
            y /= p_scalar;
            return *this;
        }

        /// @script
        template<typename U> SR_FORCE_INLINE Vector2 &operator/=(const Vector2<U> &p_v) {
            x /= p_v.x;
            y /= p_v.y;
            return *this;
        }

        /// @script
        template<typename U> SR_FORCE_INLINE Vector2 &operator-=(const Vector2<U> &p_v) {
            x -= p_v.x;
            y -= p_v.y;
            return *this;
        }

        /// @script
        template<typename U> SR_FORCE_INLINE Vector2 &operator+=(Vector2<U> v) {
            x += v.x;
            y += v.y;
            return *this;
        }

        SR_NODISCARD SR_FORCE_INLINE bool Empty() const {
            return x == 0 && y == 0;
        }

        SR_NODISCARD SR_FORCE_INLINE bool IsNotEmpty() const {
            return !Empty();
        }

        SR_NODISCARD bool HasZero() const {
            return (x == 0 || y == 0);
        }

        SR_NODISCARD bool IsNull() const {
            return (x == 0 && y == 0);
        }

        SR_NODISCARD bool HasNegative() const {
            return (x < 0 || y < 0);
        }

        SR_NODISCARD bool HasPositive() const {
            return (x > 0 || y > 0);
        }

        SR_NODISCARD Vector2 Clamp(const Vector2& min, const Vector2& max) const {
            return Vector2(
                SR_CLAMP(x, min.x, max.x),
                SR_CLAMP(y, min.y, max.y)
            );
        }

        template<typename U> SR_NODISCARD bool Contains(U value) const {
            return x == static_cast<T>(value) || y == static_cast<T>(value);
        }

        template<typename U> SR_NODISCARD bool Contains(const Vector2<U>& value) const {
            return (x >= static_cast<T>(value.x) && x <= static_cast<T>(value.y)) ||
                   (y >= static_cast<T>(value.x) && y <= static_cast<T>(value.y));
        }

        SR_FORCE_INLINE const T &operator[](int p_axis) const {
            return coord[p_axis];
        }

        SR_FORCE_INLINE T &operator[](int p_axis) {
            return coord[p_axis];
        }

        SR_NODISCARD SR_UTILS_NS::String ToString() const {
            return SR_FORMAT(std::is_floating_point_v<T> ? "({:f}, {:f})" : "({}, {})", x, y);
        }
    };

    typedef Vector2<Unit>     FVector2;
    typedef Vector2<Unit>     FPoint;
    typedef Vector2<int16_t>  SVector2;
    typedef Vector2<uint16_t> USVector2;
    typedef Vector2<int32_t>  IVector2;
    typedef Vector2<int32_t>  IPoint;
    typedef Vector2<uint32_t> UVector2;
    typedef Vector2<uint32_t> UPoint;
    typedef Vector2<bool>     BVector2;

    SR_INLINE static const FVector2 InfinityFV2 = FVector2 { UnitMAX, UnitMAX };

    constexpr IVector2 IVector2MAX = IVector2(SR_INT32_MAX);

    SR_NODISCARD SR_COMMON_DLL_API float_t DistanceToLineSegment(const FVector2& point, const FVector2& lineStart, const FVector2& lineEnd);
}

namespace std {
    template <class T> static inline void hash_vector2_combine(std::size_t & s, const T & v) {
        std::hash<T> h;
        s^= h(v) + 0x9e3779b9 + (s<< 6) + (s>> 2);
    }

    template<typename U> struct hash<SR_MATH_NS::Vector2<U>> {
        size_t operator()(SR_MATH_NS::Vector2<U> const& vec) const {
            std::size_t res = 0;
            hash_vector2_combine<U>(res, vec.x);
            hash_vector2_combine<U>(res, vec.y);
            return res;
        }
    };
}

#endif //SR_ENGINE_VECTOR2_H
