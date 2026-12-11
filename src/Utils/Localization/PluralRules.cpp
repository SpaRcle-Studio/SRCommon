//
// Created by Monika on 11.12.2026.
//

#include <Utils/Localization/PluralRules.h>
#include <Utils/Math/Mathematics.h>

namespace SR_UTILS_NS::Localization {
    static bool IsOneOf(StringView language, std::span<const StringView> languages) {
        for (auto&& code : languages) {
            if (language == code) {
                return true;
            }
        }
        return false;
    }

    StringView GetPluralCategory(StringView language, double_t value) {
        static constexpr std::array<StringView, 7> WITHOUT_PLURAL = { "ja", "ko", "zh", "th", "vi", "id", "ms" };
        static constexpr std::array<StringView, 3> EAST_SLAVIC = { "ru", "uk", "be" };
        static constexpr std::array<StringView, 2> CZECH = { "cs", "sk" };
        static constexpr std::array<StringView, 2> FRENCH = { "fr", "pt" };

        if (IsOneOf(language, WITHOUT_PLURAL)) {
            return "other";
        }

        const double_t absolute = std::abs(value);

        if (IsOneOf(language, FRENCH)) {
            return absolute < 2.0 ? "one" : "other";
        }

        if (!SR_EQUALS(absolute, std::floor(absolute))) {
            return "other";
        }

        const auto number = static_cast<uint64_t>(absolute);
        const uint64_t tens = number % 100;
        const uint64_t units = number % 10;
        const bool isFew = units >= 2 && units <= 4 && (tens < 12 || tens > 14);

        if (IsOneOf(language, EAST_SLAVIC)) {
            if (units == 1 && tens != 11) {
                return "one";
            }
            return isFew ? "few" : "many";
        }

        if (language == StringView("pl")) {
            if (number == 1) {
                return "one";
            }
            return isFew ? "few" : "many";
        }

        if (IsOneOf(language, CZECH)) {
            if (number == 1) {
                return "one";
            }
            return number >= 2 && number <= 4 ? "few" : "other";
        }

        return number == 1 ? "one" : "other";
    }
}
