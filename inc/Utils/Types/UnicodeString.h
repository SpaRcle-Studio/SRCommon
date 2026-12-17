//
// Created by Monika on 23.10.2022.
//

#ifndef SR_ENGINE_UNICODESTRING_H
#define SR_ENGINE_UNICODESTRING_H

#include <Utils/Types/CodeUnitString.h>

namespace SR_UTILS_NS {
    class SR_COMMON_DLL_API UnicodeString : public CodeUnitString<char32_t> {
        using Super = CodeUnitString<char32_t>;
    public:
        using Super::Super;

        UnicodeString() = default;
        UnicodeString(const String& str); /// NOLINT(google-explicit-constructor)

        SR_NODISCARD std::u32string_view View() const noexcept { return std::u32string_view(data(), size()); }

        SR_NODISCARD operator std::u32string_view() const noexcept { return View(); } /// NOLINT(google-explicit-constructor)

    };
}

#endif //SR_ENGINE_UNICODESTRING_H
