//
// Created by Monika on 02.01.2026.
//

#ifndef SR_ENGINE_UTILS_TYPES_OPTIONAL_H
#define SR_ENGINE_UTILS_TYPES_OPTIONAL_H

#include <Utils/stdInclude.h>
#include <Utils/Common/AssertFwd.h>

namespace SR_UTILS_NS {
    struct NullOptT {
        struct Tag {
            constexpr explicit Tag() = default;
        };

        constexpr explicit NullOptT(Tag) noexcept { }
    };

    inline constexpr NullOptT NullOpt { NullOptT::Tag() };

    struct InPlaceT {
        explicit InPlaceT() = default;
    };

    inline constexpr InPlaceT InPlace { };

    template<typename T> class Optional;

    template<typename T> struct IsOptional : std::false_type { };
    template<typename T> struct IsOptional<Optional<T>> : std::true_type { };
    template<typename T> constexpr bool IsOptionalV = IsOptional<std::remove_cvref_t<T>>::value;

    namespace OptionalDetails {
        template<typename T, typename U> constexpr bool ConvertsFromOptionalV =
            std::is_constructible_v<T, Optional<U>&> ||
            std::is_constructible_v<T, const Optional<U>&> ||
            std::is_constructible_v<T, Optional<U>&&> ||
            std::is_constructible_v<T, const Optional<U>&&> ||
            std::is_convertible_v<Optional<U>&, T> ||
            std::is_convertible_v<const Optional<U>&, T> ||
            std::is_convertible_v<Optional<U>&&, T> ||
            std::is_convertible_v<const Optional<U>&&, T>;

        template<typename T, typename U> constexpr bool AssignsFromOptionalV =
            std::is_assignable_v<T&, Optional<U>&> ||
            std::is_assignable_v<T&, const Optional<U>&> ||
            std::is_assignable_v<T&, Optional<U>&&> ||
            std::is_assignable_v<T&, const Optional<U>&&>;

        template<typename T, typename U> constexpr bool AllowValueConstructV =
            std::is_constructible_v<T, U&&> &&
            !std::is_same_v<std::remove_cvref_t<U>, InPlaceT> &&
            !std::is_same_v<std::remove_cvref_t<U>, NullOptT> &&
            !IsOptionalV<U>;

        template<typename T, typename U, typename Source> constexpr bool AllowOptionalConstructV =
            !std::is_same_v<T, U> &&
            std::is_constructible_v<T, Source> &&
            (std::is_same_v<std::remove_cv_t<T>, bool> || !ConvertsFromOptionalV<T, U>);

        template<typename T> constexpr bool IsTriviallyCopyAssignableV =
            std::is_trivially_copy_constructible_v<T> && std::is_trivially_copy_assignable_v<T> && std::is_trivially_destructible_v<T>;

        template<typename T> constexpr bool IsTriviallyMoveAssignableV =
            std::is_trivially_move_constructible_v<T> && std::is_trivially_move_assignable_v<T> && std::is_trivially_destructible_v<T>;
    }

    template<typename T> class Optional {
        static_assert(!std::is_reference_v<T>, "Optional of a reference type is not allowed.");
        static_assert(!std::is_array_v<T>, "Optional of an array type is not allowed.");
        static_assert(!std::is_same_v<std::remove_cv_t<T>, NullOptT>, "Optional of NullOptT is not allowed.");
        static_assert(!std::is_same_v<std::remove_cv_t<T>, InPlaceT>, "Optional of InPlaceT is not allowed.");
        static_assert(std::is_destructible_v<T>, "Optional requires a destructible type.");

        template<typename U> friend class Optional;

    public:
        Optional() noexcept { }

        Optional(NullOptT) noexcept { } /// NOLINT

        Optional(const Optional&) requires std::is_trivially_copy_constructible_v<T> = default;

        Optional(const Optional& other) noexcept(std::is_nothrow_copy_constructible_v<T>)
            requires (std::is_copy_constructible_v<T> && !std::is_trivially_copy_constructible_v<T>)
        {
            if (other.m_hasValue) {
                Construct(other.m_value);
            }
        }

        Optional(Optional&&) requires std::is_trivially_move_constructible_v<T> = default;

        Optional(Optional&& other) noexcept(std::is_nothrow_move_constructible_v<T>)
            requires (std::is_move_constructible_v<T> && !std::is_trivially_move_constructible_v<T>)
        {
            if (other.m_hasValue) {
                Construct(std::move(other.m_value));
            }
        }

        template<typename... Args> requires std::is_constructible_v<T, Args&&...>
        explicit Optional(InPlaceT, Args&&... args) noexcept(std::is_nothrow_constructible_v<T, Args&&...>) {
            Construct(std::forward<Args>(args)...);
        }

        template<typename U = T> requires OptionalDetails::AllowValueConstructV<T, U>
        explicit(!std::is_convertible_v<U&&, T>) Optional(U&& value) noexcept(std::is_nothrow_constructible_v<T, U&&>) { /// NOLINT
            Construct(std::forward<U>(value));
        }

        template<typename U> requires OptionalDetails::AllowOptionalConstructV<T, U, const U&>
        explicit(!std::is_convertible_v<const U&, T>) Optional(const Optional<U>& other) { /// NOLINT
            if (other.m_hasValue) {
                Construct(other.m_value);
            }
        }

        template<typename U> requires OptionalDetails::AllowOptionalConstructV<T, U, U&&>
        explicit(!std::is_convertible_v<U&&, T>) Optional(Optional<U>&& other) { /// NOLINT
            if (other.m_hasValue) {
                Construct(std::move(other.m_value));
            }
        }

        ~Optional() requires std::is_trivially_destructible_v<T> = default;

        ~Optional() {
            reset();
        }

        Optional& operator=(NullOptT) noexcept {
            reset();
            return *this;
        }

        Optional& operator=(const Optional&) requires OptionalDetails::IsTriviallyCopyAssignableV<T> = default;

        Optional& operator=(const Optional& other) noexcept(std::is_nothrow_copy_constructible_v<T> && std::is_nothrow_copy_assignable_v<T>)
            requires (std::is_copy_constructible_v<T> && std::is_copy_assignable_v<T> && !OptionalDetails::IsTriviallyCopyAssignableV<T>)
        {
            if (other.m_hasValue) {
                Assign(other.m_value);
            }
            else {
                reset();
            }
            return *this;
        }

        Optional& operator=(Optional&&) requires OptionalDetails::IsTriviallyMoveAssignableV<T> = default;

        Optional& operator=(Optional&& other) noexcept(std::is_nothrow_move_constructible_v<T> && std::is_nothrow_move_assignable_v<T>)
            requires (std::is_move_constructible_v<T> && std::is_move_assignable_v<T> && !OptionalDetails::IsTriviallyMoveAssignableV<T>)
        {
            if (other.m_hasValue) {
                Assign(std::move(other.m_value));
            }
            else {
                reset();
            }
            return *this;
        }

        template<typename U = T> requires (
            !IsOptionalV<U> &&
            !std::is_same_v<std::remove_cvref_t<U>, NullOptT> &&
            std::is_constructible_v<T, U> &&
            std::is_assignable_v<T&, U> &&
            (!std::is_scalar_v<T> || !std::is_same_v<std::decay_t<U>, T>)
        )
        Optional& operator=(U&& value) {
            Assign(std::forward<U>(value));
            return *this;
        }

        template<typename U> requires (
            !std::is_same_v<T, U> &&
            std::is_constructible_v<T, const U&> &&
            std::is_assignable_v<T&, const U&> &&
            !OptionalDetails::ConvertsFromOptionalV<T, U> &&
            !OptionalDetails::AssignsFromOptionalV<T, U>
        )
        Optional& operator=(const Optional<U>& other) {
            if (other.m_hasValue) {
                Assign(other.m_value);
            }
            else {
                reset();
            }
            return *this;
        }

        template<typename U> requires (
            !std::is_same_v<T, U> &&
            std::is_constructible_v<T, U> &&
            std::is_assignable_v<T&, U> &&
            !OptionalDetails::ConvertsFromOptionalV<T, U> &&
            !OptionalDetails::AssignsFromOptionalV<T, U>
        )
        Optional& operator=(Optional<U>&& other) {
            if (other.m_hasValue) {
                Assign(std::move(other.m_value));
            }
            else {
                reset();
            }
            return *this;
        }

    public:
        void Reset() noexcept {
            reset();
        }

        SR_NODISCARD bool HasValue() const noexcept { return m_hasValue; }
        SR_NODISCARD bool has_value() const noexcept { return m_hasValue; }

        SR_NODISCARD explicit operator bool() const noexcept { return m_hasValue; }

        SR_NODISCARD T& Value() & { return value(); }
        SR_NODISCARD const T& Value() const & { return value(); }
        SR_NODISCARD T&& Value() && { return std::move(value()); }
        SR_NODISCARD const T&& Value() const && { return std::move(value()); }

        SR_NODISCARD T& value() & {
            SRAssert2(m_hasValue, "Optional::value() : optional is empty.");
            return m_value;
        }

        SR_NODISCARD const T& value() const & {
            SRAssert2(m_hasValue, "Optional::value() : optional is empty.");
            return m_value;
        }

        SR_NODISCARD T&& value() && {
            SRAssert2(m_hasValue, "Optional::value() : optional is empty.");
            return std::move(m_value);
        }

        SR_NODISCARD const T&& value() const && {
            SRAssert2(m_hasValue, "Optional::value() : optional is empty.");
            return std::move(m_value);
        }

        template<typename U = std::remove_cv_t<T>> SR_NODISCARD T value_or(U&& defaultValue) const & {
            static_assert(std::is_copy_constructible_v<T>, "Optional::value_or() requires a copy constructible type.");
            static_assert(std::is_convertible_v<U&&, T>, "Optional::value_or() requires a default value convertible to T.");
            return m_hasValue ? m_value : static_cast<T>(std::forward<U>(defaultValue));
        }

        template<typename U = std::remove_cv_t<T>> SR_NODISCARD T value_or(U&& defaultValue) && {
            static_assert(std::is_move_constructible_v<T>, "Optional::value_or() requires a move constructible type.");
            static_assert(std::is_convertible_v<U&&, T>, "Optional::value_or() requires a default value convertible to T.");
            return m_hasValue ? std::move(m_value) : static_cast<T>(std::forward<U>(defaultValue));
        }

        SR_NODISCARD T& operator*() & noexcept { return m_value; }
        SR_NODISCARD const T& operator*() const & noexcept { return m_value; }
        SR_NODISCARD T&& operator*() && noexcept { return std::move(m_value); }
        SR_NODISCARD const T&& operator*() const && noexcept { return std::move(m_value); }

        SR_NODISCARD T* operator->() noexcept { return std::addressof(m_value); }
        SR_NODISCARD const T* operator->() const noexcept { return std::addressof(m_value); }

        template<typename... Args> requires std::is_constructible_v<T, Args&&...>
        T& emplace(Args&&... args) {
            reset();
            Construct(std::forward<Args>(args)...);
            return m_value;
        }

        void reset() noexcept {
            if (!m_hasValue) {
                return;
            }
            if constexpr (!std::is_trivially_destructible_v<T>) {
                m_value.~T();
            }
            m_hasValue = false;
        }

        void swap(Optional& other) noexcept(std::is_nothrow_move_constructible_v<T> && std::is_nothrow_swappable_v<T>)
            requires (std::is_move_constructible_v<T> && std::is_swappable_v<T>)
        {
            if (m_hasValue && other.m_hasValue) {
                using std::swap;
                swap(m_value, other.m_value);
            }
            else if (m_hasValue) {
                other.Construct(std::move(m_value));
                reset();
            }
            else if (other.m_hasValue) {
                Construct(std::move(other.m_value));
                other.reset();
            }
        }

        friend void swap(Optional& left, Optional& right) noexcept(noexcept(left.swap(right)))
            requires (std::is_move_constructible_v<T> && std::is_swappable_v<T>)
        {
            left.swap(right);
        }

    private:
        template<typename... Args> void Construct(Args&&... args) {
            new (const_cast<std::remove_cv_t<T>*>(std::addressof(m_value))) T(std::forward<Args>(args)...);
            m_hasValue = true;
        }

        template<typename U> void Assign(U&& value) {
            if (m_hasValue) {
                m_value = std::forward<U>(value);
            }
            else {
                Construct(std::forward<U>(value));
            }
        }

    private:
        union {
            T m_value;
        };
        bool m_hasValue = false;

    };

    template<typename T, typename U> requires requires (const T& left, const U& right) { static_cast<bool>(left == right); }
    SR_NODISCARD bool operator==(const Optional<T>& left, const Optional<U>& right) {
        if (left.has_value() != right.has_value()) {
            return false;
        }
        return !left.has_value() || static_cast<bool>(*left == *right);
    }

    template<typename T, typename U> requires requires (const T& left, const U& right) { static_cast<bool>(left < right); }
    SR_NODISCARD bool operator<(const Optional<T>& left, const Optional<U>& right) {
        if (!right.has_value()) {
            return false;
        }
        return !left.has_value() || static_cast<bool>(*left < *right);
    }

    template<typename T, typename U> requires requires (const T& left, const U& right) { static_cast<bool>(left > right); }
    SR_NODISCARD bool operator>(const Optional<T>& left, const Optional<U>& right) {
        if (!left.has_value()) {
            return false;
        }
        return !right.has_value() || static_cast<bool>(*left > *right);
    }

    template<typename T, typename U> requires requires (const T& left, const U& right) { static_cast<bool>(left <= right); }
    SR_NODISCARD bool operator<=(const Optional<T>& left, const Optional<U>& right) {
        if (!left.has_value()) {
            return true;
        }
        return right.has_value() && static_cast<bool>(*left <= *right);
    }

    template<typename T, typename U> requires requires (const T& left, const U& right) { static_cast<bool>(left >= right); }
    SR_NODISCARD bool operator>=(const Optional<T>& left, const Optional<U>& right) {
        if (!right.has_value()) {
            return true;
        }
        return left.has_value() && static_cast<bool>(*left >= *right);
    }

    template<typename T> SR_NODISCARD bool operator==(const Optional<T>& left, NullOptT) noexcept {
        return !left.has_value();
    }

    template<typename T, typename U> requires (!IsOptionalV<U>) && requires (const T& left, const U& right) { static_cast<bool>(left == right); }
    SR_NODISCARD bool operator==(const Optional<T>& left, const U& right) {
        return left.has_value() && static_cast<bool>(*left == right);
    }

    template<typename T, typename U> requires (!IsOptionalV<U>) && requires (const T& left, const U& right) { static_cast<bool>(left < right); }
    SR_NODISCARD bool operator<(const Optional<T>& left, const U& right) {
        return !left.has_value() || static_cast<bool>(*left < right);
    }

    template<typename T, typename U> requires (!IsOptionalV<T>) && requires (const T& left, const U& right) { static_cast<bool>(left < right); }
    SR_NODISCARD bool operator<(const T& left, const Optional<U>& right) {
        return right.has_value() && static_cast<bool>(left < *right);
    }

    template<typename T, typename U> requires (!IsOptionalV<U>) && requires (const T& left, const U& right) { static_cast<bool>(left > right); }
    SR_NODISCARD bool operator>(const Optional<T>& left, const U& right) {
        return left.has_value() && static_cast<bool>(*left > right);
    }

    template<typename T, typename U> requires (!IsOptionalV<T>) && requires (const T& left, const U& right) { static_cast<bool>(left > right); }
    SR_NODISCARD bool operator>(const T& left, const Optional<U>& right) {
        return !right.has_value() || static_cast<bool>(left > *right);
    }

    template<typename T, typename U> requires (!IsOptionalV<U>) && requires (const T& left, const U& right) { static_cast<bool>(left <= right); }
    SR_NODISCARD bool operator<=(const Optional<T>& left, const U& right) {
        return !left.has_value() || static_cast<bool>(*left <= right);
    }

    template<typename T, typename U> requires (!IsOptionalV<T>) && requires (const T& left, const U& right) { static_cast<bool>(left <= right); }
    SR_NODISCARD bool operator<=(const T& left, const Optional<U>& right) {
        return right.has_value() && static_cast<bool>(left <= *right);
    }

    template<typename T, typename U> requires (!IsOptionalV<U>) && requires (const T& left, const U& right) { static_cast<bool>(left >= right); }
    SR_NODISCARD bool operator>=(const Optional<T>& left, const U& right) {
        return left.has_value() && static_cast<bool>(*left >= right);
    }

    template<typename T, typename U> requires (!IsOptionalV<T>) && requires (const T& left, const U& right) { static_cast<bool>(left >= right); }
    SR_NODISCARD bool operator>=(const T& left, const Optional<U>& right) {
        return !right.has_value() || static_cast<bool>(left >= *right);
    }

    template<typename T, typename... Args> SR_NODISCARD Optional<T> MakeOptional(Args&&... args) {
        return Optional<T>(InPlace, std::forward<Args>(args)...);
    }
}

#endif //SR_ENGINE_UTILS_TYPES_OPTIONAL_H
