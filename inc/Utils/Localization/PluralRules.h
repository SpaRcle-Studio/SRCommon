//
// Created by Monika on 11.12.2026.
//

#ifndef SR_ENGINE_UTILS_PLURAL_RULES_H
#define SR_ENGINE_UTILS_PLURAL_RULES_H

#include <Utils/Types/String.h>

namespace SR_UTILS_NS::Localization {
    /// Категория множественного числа по правилам CLDR: one, few, many или other.
    /// Языку без своих правил достаются английские: one для 1, иначе other.
    SR_COMMON_DLL_API StringView GetPluralCategory(StringView language, double_t value);
}

#endif //SR_ENGINE_UTILS_PLURAL_RULES_H
