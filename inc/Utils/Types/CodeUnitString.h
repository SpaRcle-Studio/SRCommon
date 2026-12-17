//
// Created by Monika on 17.12.2026.
//

#ifndef SR_ENGINE_UTILS_CODE_UNIT_STRING_H
#define SR_ENGINE_UTILS_CODE_UNIT_STRING_H

#include <Utils/Types/Vector.h>

namespace SR_UTILS_NS {
    /// Строка из кодовых единиц шире байта. Непустой буфер всегда заканчивается нулём, который не входит в size().
    template<typename T> class CodeUnitString {
    public:
        using CharType = T;
        using value_type = T;
        using Iterator = T*;
        using ConstIterator = const T*;

        static constexpr auto npos { static_cast<SizeType>(-1) };

    public:
        CodeUnitString() = default;

        CodeUnitString(const T* pData) /// NOLINT
            : CodeUnitString(pData, GetLength(pData))
        { }

        CodeUnitString(const T* pData, SizeType size) {
            append(pData, size);
        }

        CodeUnitString(SizeType count, T fillChar) {
            resize(count, fillChar);
        }

    public:
        bool operator==(const CodeUnitString& other) const noexcept {
            return size() == other.size() && std::equal(begin(), end(), other.begin());
        }

        bool operator!=(const CodeUnitString& other) const noexcept {
            return !(*this == other);
        }

        CodeUnitString& operator+=(const CodeUnitString& other) {
            return append(other.data(), other.size());
        }

        CodeUnitString& operator+=(const T* pData) {
            return append(pData, GetLength(pData));
        }

        SR_NODISCARD T& operator[](SizeType position) noexcept { return data()[position]; }
        SR_NODISCARD const T& operator[](SizeType position) const noexcept { return data()[position]; }

    public:
        SR_NODISCARD bool empty() const noexcept { return size() == 0; }
        SR_NODISCARD SizeType size() const noexcept { return m_buffer.empty() ? 0 : m_buffer.size() - 1; }

        SR_NODISCARD Iterator begin() noexcept { return data(); }
        SR_NODISCARD Iterator end() noexcept { return data() + size(); }
        SR_NODISCARD ConstIterator begin() const noexcept { return data(); }
        SR_NODISCARD ConstIterator end() const noexcept { return data() + size(); }

        SR_NODISCARD const T* c_str() const noexcept { return data(); }
        SR_NODISCARD const T* data() const noexcept { return m_buffer.empty() ? &TERMINATOR : m_buffer.data(); }
        /// У пустой строки указывает на общий ноль, писать в него нельзя.
        SR_NODISCARD T* data() noexcept { return const_cast<T*>(static_cast<const CodeUnitString*>(this)->data()); }

        void clear() noexcept {
            m_buffer.clear();
        }

        void reserve(SizeType size) {
            m_buffer.reserve(size + 1);
        }

        void resize(SizeType newSize, T fillChar = T()) {
            const SizeType oldSize = size();
            m_buffer.resize(newSize + 1);
            for (SizeType i = oldSize; i < newSize; ++i) {
                m_buffer[i] = fillChar;
            }
            m_buffer[newSize] = T();
        }

        void push_back(T value) {
            if (m_buffer.empty()) {
                m_buffer.push_back(value);
            }
            else {
                m_buffer.back() = value;
            }
            m_buffer.push_back(T());
        }

        /// pData не должен указывать внутрь этой строки: буфер может быть выделен заново.
        CodeUnitString& append(const T* pData, SizeType count) {
            if (count == 0) {
                return *this;
            }
            const SizeType oldSize = size();
            resize(oldSize + count);
            memcpy(m_buffer.data() + oldSize, pData, count * sizeof(T));
            return *this;
        }

        Iterator erase(ConstIterator first, ConstIterator last) {
            const SizeType position = static_cast<SizeType>(first - begin());
            if (first != last) {
                const SizeType newSize = size() - static_cast<SizeType>(last - first);
                memmove(data() + position, last, static_cast<SizeType>(end() - last) * sizeof(T));
                resize(newSize);
            }
            return begin() + position;
        }

        SR_NODISCARD SizeType find(T value, SizeType position = 0) const noexcept {
            for (SizeType i = position; i < size(); ++i) {
                if (data()[i] == value) {
                    return i;
                }
            }
            return npos;
        }

    private:
        SR_NODISCARD static SizeType GetLength(const T* pData) noexcept {
            SizeType length = 0;
            while (pData && pData[length] != T()) {
                ++length;
            }
            return length;
        }

    private:
        static constexpr T TERMINATOR = T();

        Vector<T> m_buffer;

    };

    /// Строка для системных API, принимающих wchar_t.
    using WideString = CodeUnitString<wchar_t>;
}

#endif //SR_ENGINE_UTILS_CODE_UNIT_STRING_H
