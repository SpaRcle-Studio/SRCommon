//
// Created by Monika on 02.12.2026.
//

#include <Utils/Types/StringScriptApi.h>
#include <Utils/Reflection/NativeApi.h>
#include <Utils/Localization/Grapheme.h>

namespace SR_UTILS_NS::StringScriptApi {
    uint32_t Length(StringView self) {
        return static_cast<uint32_t>(self.size());
    }

    uint32_t Size(StringView self) {
        return static_cast<uint32_t>(self.size());
    }

    bool IsEmpty(StringView self) {
        return self.empty();
    }

    uint32_t ByteAt(StringView self, uint32_t index) {
        if (index >= self.size()) {
            Reflection::RaiseNativeError("String byte index out of bounds");
            return 0;
        }
        return static_cast<uint8_t>(self[index]);
    }

    uint32_t Index(StringView self, uint32_t index) {
        return ByteAt(self, index);
    }

    String Substring(StringView self, uint32_t begin, uint32_t count) {
        if (begin > self.size()) {
            Reflection::RaiseNativeError("String byte range out of bounds");
            return String();
        }

        const SizeType length = count == UINT32_MAX ? self.size() - begin : count;
        if (length > self.size() - begin) {
            Reflection::RaiseNativeError("String byte range out of bounds");
            return String();
        }

        return String(self.substr(begin, length));
    }

    String Substr(StringView self, uint32_t begin, uint32_t count) {
        return Substring(self, begin, count);
    }

    uint32_t GraphemeCount(StringView self) {
        /// буфер переиспользуется: вызывается из покадровых скриптов
        static thread_local Vector<Localization::GraphemeCodepoint> codepoints;
        uint32_t count = 0;
        if (!Localization::DecodeGraphemes(self, codepoints, count)) {
            Reflection::RaiseNativeError("Invalid UTF-8 string");
            return 0;
        }
        return count;
    }

    Vector<uint32_t> GraphemeStarts(StringView self) {
        static thread_local Vector<Localization::GraphemeCodepoint> codepoints;
        uint32_t count = 0;
        Vector<uint32_t> starts;
        if (!Localization::DecodeGraphemes(self, codepoints, count)) {
            Reflection::RaiseNativeError("Invalid UTF-8 string");
            return starts;
        }

        starts.reserve(count);
        for (auto&& codepoint : codepoints) {
            if (codepoint.grapheme == starts.size()) {
                starts.emplace_back(static_cast<uint32_t>(codepoint.byteOffset));
            }
        }
        return starts;
    }

    uint64_t Fnv1a64(StringView self) {
        uint64_t hash = 0xcbf29ce484222325ull;
        for (SizeType i = 0; i < self.size(); ++i) {
            hash ^= static_cast<uint8_t>(self[i]);
            hash *= 0x100000001b3ull;
        }
        return hash;
    }

    bool StartsWith(StringView self, StringView prefix) {
        return self.starts_with(prefix);
    }

    bool EndsWith(StringView self, StringView suffix) {
        return suffix.empty() || self.ends_with(suffix);
    }

    bool Contains(StringView self, StringView text) {
        return self.contains(text);
    }

    int64_t Find(StringView self, StringView text, uint32_t begin) {
        const SizeType position = self.find(text, begin);
        return position == StringView::npos ? -1 : static_cast<int64_t>(position);
    }

    int64_t FindLastOf(StringView self, StringView characters, uint32_t begin) {
        const SizeType position = self.find_last_of(characters, begin == UINT32_MAX ? StringView::npos : begin);
        return position == StringView::npos ? -1 : static_cast<int64_t>(position);
    }

    int32_t Compare(StringView self, StringView other) {
        if (self < other) {
            return -1;
        }
        return self > other ? 1 : 0;
    }

    bool Equals(StringView self, const String& other) {
        return self == other.ToStringView();
    }

    bool Equals(StringView self, StringView other) {
        return self == other;
    }

    String Add(StringView self, const String& other) {
        return String(self) + other;
    }

    String Add(StringView self, StringView other) {
        return String(self) + other;
    }

    String Add(StringView self, int64_t value) {
        return String(self) + "{}"_format(value);
    }

    String Add(StringView self, float_t value) {
        return String(self) + "{}"_format(value);
    }

    String Add(StringView self, double_t value) {
        return String(self) + "{}"_format(value);
    }

    String AddReversed(StringView self, int64_t value) {
        return "{}"_format(value) + self;
    }

    String AddReversed(StringView self, float_t value) {
        return "{}"_format(value) + self;
    }

    String AddReversed(StringView self, double_t value) {
        return "{}"_format(value) + self;
    }

    static bool IsSpace(char symbol) {
        return std::isspace(static_cast<unsigned char>(symbol)) != 0;
    }

    String Trim(StringView self) {
        return TrimEnd(TrimStart(self));
    }

    String TrimStart(StringView self) {
        SizeType begin = 0;
        while (begin < self.size() && IsSpace(self[begin])) {
            ++begin;
        }
        return String(self.substr(begin));
    }

    String TrimEnd(StringView self) {
        SizeType end = self.size();
        while (end > 0 && IsSpace(self[end - 1])) {
            --end;
        }
        return String(self.substr(0, end));
    }

    String ToLower(StringView self) {
        String result(self);
        result.ToLowerInPlace();
        return result;
    }

    String ToUpper(StringView self) {
        String result(self);
        result.ToUpperInPlace();
        return result;
    }

    String Replace(StringView self, StringView from, StringView to) {
        if (from.empty()) {
            return String(self);
        }

        String result;
        result.reserve(self.size());

        SizeType begin = 0;
        SizeType position = self.find(from, begin);
        while (position != StringView::npos) {
            result += self.substr(begin, position - begin);
            result += to;
            begin = position + from.size();
            position = self.find(from, begin);
        }
        result += self.substr(begin);

        return result;
    }

    Vector<String> Split(StringView self, StringView separator) {
        Vector<String> parts;
        if (separator.empty()) {
            parts.emplace_back(self);
            return parts;
        }

        SizeType begin = 0;
        SizeType position = self.find(separator, begin);
        while (position != StringView::npos) {
            parts.emplace_back(self.substr(begin, position - begin));
            begin = position + separator.size();
            position = self.find(separator, begin);
        }
        parts.emplace_back(self.substr(begin));

        return parts;
    }

    Vector<String> SplitWords(StringView self) {
        Vector<String> words;
        SizeType i = 0;

        while (i < self.size()) {
            while (i < self.size() && IsSpace(self[i])) {
                ++i;
            }

            const SizeType begin = i;
            while (i < self.size() && !IsSpace(self[i])) {
                ++i;
            }

            if (begin != i) {
                words.emplace_back(self.substr(begin, i - begin));
            }
        }

        return words;
    }

    /// strtod сам по себе пропускает ведущие пробелы и принимает inf, nan и шестнадцатеричную запись
    static bool IsDecimalNumber(StringView text, bool allowFraction) {
        SizeType i = 0;
        if (i < text.size() && (text[i] == '+' || text[i] == '-')) {
            ++i;
        }

        SizeType digits = 0;
        while (i < text.size() && text[i] >= '0' && text[i] <= '9') {
            ++i;
            ++digits;
        }

        if (allowFraction && i < text.size() && text[i] == '.') {
            ++i;
            while (i < text.size() && text[i] >= '0' && text[i] <= '9') {
                ++i;
                ++digits;
            }
        }

        if (digits == 0) {
            return false;
        }

        if (allowFraction && i < text.size() && (text[i] == 'e' || text[i] == 'E')) {
            ++i;
            if (i < text.size() && (text[i] == '+' || text[i] == '-')) {
                ++i;
            }

            const SizeType exponentBegin = i;
            while (i < text.size() && text[i] >= '0' && text[i] <= '9') {
                ++i;
            }

            if (exponentBegin == i) {
                return false;
            }
        }

        return i == text.size();
    }

    bool IsNumber(StringView self) {
        return IsDecimalNumber(self, true);
    }

    bool IsInteger(StringView self) {
        return IsDecimalNumber(self, false);
    }

    int64_t ToInt(StringView self, int64_t fallback) {
        if (!IsInteger(self)) {
            return fallback;
        }

        const String buffer(self);
        errno = 0;
        const int64_t value = std::strtoll(buffer.c_str(), nullptr, 10);
        return errno == ERANGE ? fallback : value;
    }

    float_t ToFloat(StringView self, float_t fallback) {
        return static_cast<float_t>(ToDouble(self, static_cast<double_t>(fallback)));
    }

    double_t ToDouble(StringView self, double_t fallback) {
        if (!IsNumber(self)) {
            return fallback;
        }

        const String buffer(self);
        return std::strtod(buffer.c_str(), nullptr);
    }

    String FromFloat(double_t value, uint32_t precision) {
        return "{:.{}f}"_format(value, precision);
    }

    String Join(const Vector<String>& parts, StringView separator) {
        String result;
        for (SizeType i = 0; i < parts.size(); ++i) {
            if (i > 0) {
                result += separator;
            }
            result += parts[i];
        }
        return result;
    }

    String ToHex(uint64_t value, uint32_t width) {
        return "{:0{}x}"_format(value, width);
    }

    Path Append(const Path& self, const String& suffix) {
        return Path(self.ToStringRef() + suffix);
    }
}
