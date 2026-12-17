//
// Created by Monika on 23.10.2022.
//

#include <Utils/Types/UnicodeString.h>
#include <Utils/Localization/Encoding.h>

namespace SR_UTILS_NS {
    UnicodeString::UnicodeString(const String& str) {
        Localization::UtfToUtf<char32_t, char>(*this, str.begin(), str.end());
    }
}
