//
// Created by Monika on 02.05.2026.
//

#include <Utils/Types/String.h>
#include <Utils/FileSystem/Path.h>

namespace SR_UTILS_NS {
    String::String() = default;

    String::String(const char* str, SizeType size, IAllocator* pAllocator)
        : m_allocator(pAllocator)
    {
        resize(size);
        if (m_data) {
            memcpy(m_data, str, m_size);
        }
    }

    String::String(IAllocator* pAllocator) {
        m_allocator = pAllocator;
    }

    String::String(StringView str, IAllocator* pAllocator)
        : String(str.data(), str.size(), pAllocator)
    { }

    String::String(const String& str, IAllocator* pAllocator)
        : String(str.m_data, str.m_size, pAllocator)
    { }

    String::String(SizeType count, char fillChar) {
        resize(count, fillChar);
    }

    String::String(const char* str)
        : String(StringView(str))
    { }

    String::String(StringAtom str)
        : String(str.ToStringView())
    { }

    String::String(const String& other)
        : String(other.m_data, other.m_size, other.m_allocator)
    { }

    String::String(String&& other) noexcept
        : m_data(other.m_data)
        , m_size(other.m_size)
        , m_capacity(other.m_capacity)
        , m_allocator(other.m_allocator)
    {
        other.m_data = nullptr;
        other.m_size = 0;
        other.m_capacity = 0;
        other.m_allocator = nullptr;
    }

    String::~String() {
        if (m_data) {
            if (m_allocator) {
                m_allocator->Free(m_data, m_capacity + 1);
            }
            else {
                SRFree(m_data);
            }
        }
    }

    void String::Deallocate() {
        if (m_data) {
            if (m_allocator) {
                m_allocator->Free(m_data, m_capacity + 1);
            }
            else {
                SRFree(m_data);
            }
        }
        m_data = nullptr;
        m_size = 0;
        m_capacity = 0;
    }

    bool String::IsOwnData(const char* str) const noexcept {
        return m_data && str >= m_data && str <= m_data + m_size;
    }

    String& String::operator=(const char* str) {
        return *this = StringView(str);
    }

    String& String::operator=(StringView str) {
        if (IsOwnData(str.data())) {
            SubStrInPlace(static_cast<SizeType>(str.data() - m_data), str.size());
            return *this;
        }

        resize(str.size());
        if (m_data) {
            memcpy(m_data, str.data(), m_size);
        }
        return *this;
    }

    String& String::operator=(StringAtom str) {
        return *this = str.ToStringView();
    }

    String& String::operator=(const String& other) {
        if (this == &other) {
            return *this;
        }
        if (m_allocator != other.m_allocator) {
            Deallocate();
            m_allocator = other.m_allocator;
        }
        resize(other.m_size);
        if (m_data) {
            memcpy(m_data, other.m_data, m_size);
        }
        return *this;
    }

    String& String::operator=(String&& other) noexcept {
        if (this != &other) {
            Deallocate();
            m_data = other.m_data;
            m_size = other.m_size;
            m_capacity = other.m_capacity;
            m_allocator = other.m_allocator;

            other.m_allocator = nullptr;
            other.m_data = nullptr;
            other.m_size = 0;
            other.m_capacity = 0;
        }
        return *this;
    }

    String& String::operator+=(const String& rhs) { return append(rhs.m_data, rhs.m_size); }
    String& String::operator+=(StringView rhs) { return append(rhs.data(), rhs.size()); }
    String& String::operator+=(StringAtom rhs) { return *this += rhs.ToStringView(); }
    String& String::operator+=(const char* rhs) { return *this += StringView(rhs); }
    String& String::operator+=(const char rhs) {
        if (m_size + 1 > m_capacity) {
            reserve(SR_MAX(m_size + 1, m_capacity * 2));
        }
        m_data[m_size] = rhs;
        m_size++;
        m_data[m_size] = '\0';
        return *this;
    }

    String String::operator+(const String& rhs) const { return *this + rhs.ToStringView(); }
    String String::operator+(const char* rhs) const { return *this + StringView(rhs); }

    bool String::operator==(const String& rhs) const noexcept {
        if (m_size != rhs.m_size) {
            return false;
        }

        if (m_size == 0) {
            return true;
        }

        return memcmp(m_data, rhs.m_data, m_size) == 0;
    }
    bool String::operator==(const StringView& rhs) const noexcept {
        if (m_size != rhs.size()) {
            return false;
        }

        if (m_size == 0) {
            return true;
        }

        return memcmp(m_data, rhs.data(), m_size) == 0;
    }
    bool String::operator!=(const StringView& rhs) const noexcept { return !(*this == rhs); }
    bool String::operator!=(const String& rhs) const noexcept { return !(*this == rhs); }
    bool String::operator==(const char* rhs) const noexcept {
        if (!rhs) {
            return m_size == 0;
        }
        size_t rhsSize = strlen(rhs);
        if (m_size != rhsSize) {
            return false;
        }
        return m_size == 0 || memcmp(m_data, rhs, m_size) == 0;
    }
    bool String::operator!=(const char* rhs) const noexcept { return !(*this == rhs); }
    bool String::operator<(const String& other) const noexcept { return ToStringView() < other.ToStringView(); }
    bool String::operator>(const String& other) const noexcept { return other < *this; }

    char String::operator[](size_t index) const {
        if (index >= m_size) {
            SRHalt("String::operator[]() : index out of bounds!");
            return '\0';
        }
        return m_data[index];
    }

    char& String::operator[](size_t index) {
        if (index >= m_size) {
            SRHalt("String::operator[]() : index out of bounds!");
            static char dummy = '\0';
            return dummy;
        }
        return m_data[index];
    }

    const char* String::c_str() const { return m_data ? m_data : ""; }

    SizeType String::size() const { return m_size; }
    SizeType String::length() const { return m_size; }
    SizeType String::capacity() const { return m_capacity; }

    bool String::empty() const { return m_size == 0; }

    const char* String::data() const { return m_data; }
    char* String::data() { return m_data; }

    const char* String::begin() const { return m_data; }
    const char* String::end() const { return m_data ? m_data + m_size : nullptr; }
    char* String::begin() { return m_data; }
    char* String::end() { return const_cast<char*>(m_data ? m_data + m_size : nullptr); }

    SizeType String::find(const char* str, SizeType pos) const { return find(StringView(str), pos); }
    SizeType String::find(const String& str, SizeType pos) const { return find(str.ToStringView(), pos); }
    SizeType String::find(StringView str, SizeType pos) const { return ToStringView().find(str, pos); }
    SizeType String::find(char c, SizeType pos) const {
        if (pos >= m_size) {
            return npos;
        }
        const auto* found = static_cast<const char*>(memchr(m_data + pos, c, m_size - pos));
        return found ? static_cast<SizeType>(found - m_data) : npos;
    }
    SizeType String::rfind(char c, SizeType pos) const {
        if (empty()) {
            return npos;
        }
        SizeType searchStart = pos < m_size ? pos : m_size - 1;
        for (int64_t i = searchStart; i >= 0; --i) {
            if (m_data[i] == c) {
                return static_cast<SizeType>(i);
            }
        }
        return npos;
    }

    char& String::back() {
        if (m_size == 0) {
            SRHalt("String::back() : string is empty!");
            static char dummy = '\0';
            return dummy;
        }
        return m_data[m_size - 1];
    }
    const char& String::back() const { return const_cast<String*>(this)->back(); }

    StringView String::view() const {
        return ToStringView();
    }

    StringView String::ToStringView() const {
        return StringView(m_data ? m_data : "", m_size);
    }

    bool String::starts_with(StringView prefix) const {
        return ToStringView().starts_with(prefix);
    }

    bool String::ends_with(StringView suffix) const {
        return ToStringView().ends_with(suffix);
    }

    bool String::contains(StringView str) const {
        return find(str) != npos;
    }

    String String::substr(SizeType pos, SizeType count) const {
        if (pos >= m_size || empty()) {
            return String();
        }
        SizeType maxCount = m_size - pos;
        if (count > maxCount) {
            count = maxCount;
        }
        return String(StringView(m_data + pos, count));
    }

    void String::reserve(SizeType newSize) {
        if (newSize <= m_capacity) {
            return;
        }
        char* newData = (char*)(m_allocator ? m_allocator->Allocate(newSize + 1) : SRMalloc(newSize + 1));
        if (m_data) {
            memcpy(newData, m_data, m_size);
            if (m_allocator) {
                m_allocator->Free(m_data, m_capacity + 1);
            }
            else {
                SRFree(m_data);
            }
        }
        newData[m_size] = '\0';
        m_data = newData;
        m_capacity = newSize;
    }

    String& String::append(const String& str) {
        return append(str.m_data, str.m_size);
    }
    String& String::append(const StringView& str) {
        return append(str.data(), str.size());
    }
    String& String::append(const char* str) {
        return append(StringView(str));
    }

    String& String::append(char c) {
        if (m_size + 1 > m_capacity) {
            reserve(m_capacity > 0 ? m_capacity * 2 : 8);
        }
        m_data[m_size] = c;
        m_size++;
        m_data[m_size] = '\0';
        return *this;
    }

    String& String::append(const char* str, SizeType count) {
        if (count == 0) {
            return *this;
        }
        SizeType newSize = m_size + count;
        if (newSize > m_capacity) {
            /// str may point into this string, reserve() frees the old buffer
            const bool isOwnData = IsOwnData(str);
            const SizeType offset = isOwnData ? static_cast<SizeType>(str - m_data) : 0;
            reserve(SR_MAX(newSize, m_capacity * 2));
            if (isOwnData) {
                str = m_data + offset;
            }
        }
        memcpy(m_data + m_size, str, count);
        m_size = newSize;
        m_data[newSize] = '\0';
        return *this;
    }

    void String::push_back(char c) {
        if (m_size + 1 > m_capacity) {
            reserve(m_capacity > 0 ? m_capacity * 2 : 8);
        }
        m_data[m_size] = c;
        m_size++;
        m_data[m_size] = '\0';
    }

    void String::resize(SizeType newSize) {
        if (newSize > m_capacity) {
            reserve(SR_MAX(newSize, m_capacity * 2));
        }
        if (m_data) {
            m_data[newSize] = '\0';
        }
        m_size = newSize;
    }

    void String::resize(SizeType newSize, char fillChar) {
        if (newSize > m_size) {
            if (newSize > m_capacity) {
                reserve(SR_MAX(newSize, m_capacity * 2));
            }
            if (m_data) {
                memset(m_data + m_size, fillChar, newSize - m_size);
            }
        }
        m_size = newSize;
        if (m_data) {
            m_data[m_size] = '\0';
        }
    }

    void String::clear() {
        if (m_data) {
            m_data[0] = '\0';
        }
        m_size = 0;
    }

    void String::shrink_to_fit() {
        if (m_capacity == m_size) {
            return;
        }

        if (m_size == 0) {
            if (m_data) {
                if (m_allocator) {
                    m_allocator->Free(m_data, m_capacity + 1);
                }
                else {
                    SRFree(m_data);
                }
            }

            m_data = nullptr;
            m_capacity = 0;
            return;
        }

        char* newData = (char*)(m_allocator ? m_allocator->Allocate(m_size + 1) : SRMalloc(m_size + 1));
        if (!newData) {
            SRHalt("Failed to allocate!");
            return;
        }

        memcpy(newData, m_data, m_size);
        newData[m_size] = '\0';

        if (m_allocator) {
            m_allocator->Free(m_data, m_capacity + 1);
        }
        else {
            SRFree(m_data);
        }

        m_data = newData;
        m_capacity = m_size;
    }

    void String::ToLowerInPlace() {
        for (SizeType i = 0; i < m_size; ++i) {
            m_data[i] = static_cast<char>(tolower(static_cast<unsigned char>(m_data[i])));
        }
    }

    void String::ToUpperInPlace() {
        for (SizeType i = 0; i < m_size; ++i) {
            m_data[i] = static_cast<char>(toupper(static_cast<unsigned char>(m_data[i])));
        }
    }

    void String::SubStrInPlace(SizeType pos, SizeType count) {
        if (pos >= m_size || empty()) {
            clear();
            return;
        }
        SizeType maxCount = m_size - pos;
        if (count > maxCount) {
            count = maxCount;
        }
        memmove(m_data, m_data + pos, count);
        m_size = count;
        m_data[m_size] = '\0';
    }

    String String::DetachAllocator() const {
        return String(m_data, m_size, nullptr);
    }

    bool String::HasAllocator() const {
        return m_allocator;
    }

    String& String::append(String::const_iterator first, String::const_iterator last) {
        return append(first, static_cast<SizeType>(last - first));
    }

    String::String(StringView str) {
        resize(str.size());
        if (m_data) {
            memcpy(m_data, str.data(), m_size);
        }
    }

    String::operator StringView() const {
        return ToStringView();
    }

    String& String::erase(SizeType pos, SizeType count) {
        if (pos >= m_size) {
            return *this;
        }

        const size_t eraseCount = std::min(count, m_size - pos);
        if (eraseCount == 0) {
            return *this;
        }

        std::memmove(
            m_data + pos,
            m_data + pos + eraseCount,
            m_size - pos - eraseCount
        );

        m_size -= eraseCount;
        m_data[m_size] = '\0';

        return *this;
    }

    String String::erase(SizeType pos, SizeType count) const {
        String result(*this);
        result.erase(pos, count);
        return result;
    }

    SizeType String::find_first_of(char c, SizeType pos) const {
        if (pos >= m_size) {
            return npos;
        }
        const auto* found = static_cast<const char*>(memchr(m_data + pos, c, m_size - pos));
        return found ? static_cast<SizeType>(found - m_data) : npos;
    }

    SizeType String::find_first_of(StringView str, SizeType pos) const {
        if (pos >= m_size || empty()) {
            return npos;
        }
        for (SizeType i = pos; i < m_size; ++i) {
            if (str.find(m_data[i]) != StringView::npos) {
                return i;
            }
        }
        return npos;
    }

    String String::operator+(StringView rhs) const {
        if (m_size == 0) {
            return String(rhs);
        }
        if (rhs.empty()) {
            return *this;
        }
        String result;
        SizeType newSize = m_size + rhs.size();
        result.resize(newSize);
        memcpy(result.m_data, m_data, m_size);
        memcpy(result.m_data + m_size, rhs.data(), rhs.size());
        result.m_data[newSize] = '\0';
        return result;
    }

    SizeType String::find_last_of(StringView str, SizeType pos) const {
        if (empty()) {
            return npos;
        }
        SizeType searchStart = pos < m_size ? pos : m_size - 1;
        for (int64_t i = searchStart; i >= 0; --i) {
            if (str.find(m_data[i]) != StringView::npos) {
                return static_cast<SizeType>(i);
            }
        }
        return npos;
    }

    SizeType String::find_last_of(char c, SizeType pos) const {
        if (empty()) {
            return npos;
        }
        SizeType searchStart = pos < m_size ? pos : m_size - 1;
        for (int64_t i = searchStart; i >= 0; --i) {
            if (m_data[i] == c) {
                return static_cast<SizeType>(i);
            }
        }
        return npos;
    }

    void String::remove_prefix(SizeType n) {
        if (n > m_size) {
            SRHalt("String::remove_prefix() : prefix size exceeds string size!");
            clear();
            return;
        }
        memmove(m_data, m_data + n, m_size - n);
        m_size -= n;
        m_data[m_size] = '\0';
    }

    void String::remove_suffix(SizeType n) {
        if (n > m_size) {
            SRHalt("String::remove_suffix() : suffix size exceeds string size!");
            clear();
            return;
        }
        m_size -= n;
        m_data[m_size] = '\0';
    }

    bool String::ends_with(char c) const {
        return m_size > 0 && m_data[m_size - 1] == c;
    }

    void String::insert(SizeType pos, StringView str) {
        if (pos > m_size) {
            SRHalt("String::insert() : position exceeds string size!");
            return;
        }
        if (str.empty()) {
            return;
        }
        if (IsOwnData(str.data())) {
            const String copy(str);
            insert(pos, copy.ToStringView());
            return;
        }
        SizeType newSize = m_size + str.size();
        if (newSize > m_capacity) {
            reserve(SR_MAX(newSize, m_capacity * 2));
        }
        memmove(m_data + pos + str.size(), m_data + pos, m_size - pos);
        memcpy(m_data + pos, str.data(), str.size());
        m_size = newSize;
        m_data[m_size] = '\0';
    }

    char& String::front() {
        if (m_size == 0) {
            SRHalt("String::front() : string is empty!");
            static char dummy = '\0';
            return dummy;
        }
        return m_data[0];
    }

    const char& String::front() const {
        return const_cast<String*>(this)->front();
    }

    String::iterator String::erase(String::const_iterator const first, String::const_iterator const last) {
        const SizeType offset = first - m_data;
        erase(offset, static_cast<SizeType>(last - first));
        return begin() + offset;
    }

    void StringView::remove_prefix(SizeType n) {
        if (n > m_size) {
            SRHalt("StringView::remove_prefix() : prefix size exceeds string size!");
            m_data = nullptr;
            m_size = 0;
            return;
        }
        m_data += n;
        m_size -= n;
    }

    void StringView::remove_suffix(SizeType n) {
        if (n > m_size) {
            SRHalt("StringView::remove_suffix() : suffix size exceeds string size!");
            m_data = nullptr;
            m_size = 0;
            return;
        }
        m_size -= n;
    }

    void StringView::clear() {
        m_data = nullptr;
        m_size = 0;
    }

    char& StringView::back() {
        if (m_size == 0) {
            SRHalt("StringView::back() : string is empty!");
            static char dummy = '\0';
            return dummy;
        }
        return const_cast<char*>(m_data)[m_size - 1];
    }
    const char& StringView::back() const { return const_cast<StringView*>(this)->back(); }

    StringView StringView::substr(SizeType pos, SizeType count) const {
        if (pos >= m_size || empty()) {
            return StringView();
        }
        SizeType maxCount = m_size - pos;
        if (count > maxCount) {
            count = maxCount;
        }
        return StringView(m_data + pos, count);
    }

    StringView& StringView::erase(SizeType pos, SizeType count) {
        if (pos >= m_size || empty()) {
            return *this;
        }
        SizeType maxCount = m_size - pos;
        if (count > maxCount) {
            count = maxCount;
        }
        if (pos != 0 && count != maxCount) {
            SRHalt("StringView::erase() : only a prefix or a suffix can be erased!");
            return *this;
        }
        if (pos == 0) {
            m_data += count;
        }
        m_size -= count;
        return *this;
    }

    void StringView::HaltOutOfBounds() {
        SRHalt("StringView::operator[]() : index out of bounds!");
    }

    SizeType StringView::find(const char* str, SizeType pos) const {
        return find(StringView(str), pos);
    }

    SizeType StringView::find(StringView str, SizeType pos) const {
        if (pos >= m_size || empty()) {
            return npos;
        }
        const char* found = std::search(m_data + pos, m_data + m_size, str.data(), str.data() + str.size());
        if (found != m_data + m_size) {
            return static_cast<SizeType>(found - m_data);
        }
        return npos;
    }

    SizeType StringView::find(const String& str, SizeType pos) const {
        return find(StringView(str), pos);
    }

    SizeType StringView::find(char c, SizeType pos) const {
        if (pos >= m_size || empty()) {
            return npos;
        }
        const char* found = static_cast<const char*>(memchr(m_data + pos, c, m_size - pos));
        if (found) {
            return static_cast<SizeType>(found - m_data);
        }
        return npos;
    }

    bool StringView::operator==(const String& rhs) const noexcept { return *this == rhs.ToStringView(); }
    bool StringView::operator!=(const String& rhs) const noexcept { return !(*this == rhs); }
    bool StringView::operator<(const StringView& other) const noexcept {
        const SizeType common = std::min(m_size, other.m_size);
        if (common > 0 && m_data != other.m_data) {
            const int32_t cmp = memcmp(m_data, other.m_data, common);
            if (cmp != 0) {
                return cmp < 0;
            }
        }
        return m_size < other.m_size;
    }
    bool StringView::operator>(const StringView& other) const noexcept { return other < *this; }

    StringView::operator String() const {
        return String(*this);
    }

    bool StringView::contains(StringView str) const {
        return find(str) != npos;
    }

    bool StringView::ends_with(StringView str) const {
        const size_t n = str.size();
        return n <= m_size && std::memcmp(m_data + m_size - n, str.data(), n) == 0;
    }

    bool StringView::starts_with(StringView str) const {
        if (str.size() > m_size) {
            return false;
        }
        return std::equal(str.begin(), str.end(), m_data);
    }

    char& StringView::front() {
        if (m_size == 0) {
            SRHalt("StringView::front() : string is empty!");
            static char dummy = '\0';
            return dummy;
        }
        return const_cast<char&>(m_data[0]);
    }

    const char& StringView::front() const {
        return const_cast<StringView*>(this)->front();
    }

    StringView::StringView(const Path& path) {
        *this = path.ToStringView();
    }

    SizeType StringView::find_last_of(char c, SizeType pos) const {
        if (empty()) {
            return npos;
        }
        SizeType searchStart = pos < m_size ? pos : m_size - 1;
        for (int64_t i = searchStart; i >= 0; --i) {
            if (m_data[i] == c) {
                return static_cast<SizeType>(i);
            }
        }
        return npos;
    }

    SizeType StringView::find_last_of(StringView str, SizeType pos) const {
        if (empty()) {
            return npos;
        }
        SizeType searchStart = pos < m_size ? pos : m_size - 1;
        for (int64_t i = searchStart; i >= 0; --i) {
            if (str.find(m_data[i]) != StringView::npos) {
                return static_cast<SizeType>(i);
            }
        }
        return npos;
    }

    SizeType StringView::find_first_not_of(char c, SizeType pos) const {
        for (SizeType i = pos; i < m_size; ++i) {
            if (m_data[i] != c) {
                return i;
            }
        }
        return npos;
    }

    bool StringView::starts_with(char c) const {
        return !empty() && m_data[0] == c;
    }
}

SR_UTILS_NS::String operator+(const char* lhs, const SR_UTILS_NS::String& rhs) {
    return SR_UTILS_NS::String(lhs) + rhs;
}
SR_UTILS_NS::String operator+(SR_UTILS_NS::StringView lhs, const SR_UTILS_NS::String& rhs) {
    return SR_UTILS_NS::String(lhs) + rhs;
}
