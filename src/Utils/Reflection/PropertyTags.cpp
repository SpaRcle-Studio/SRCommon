//
// Created by Monika on 03.12.2026.
//

#include <Utils/Reflection/PropertyTags.h>

namespace SR_UTILS_NS::Reflection::PropertyTags {
    /// Заполняется при статической инициализации модулей, дальше только читается
    static Set<StringAtom>& GetRegisteredTags() {
        static Set<StringAtom> tags;
        return tags;
    }

    bool Register(StringAtom name) {
        GetRegisteredTags().insert(name);
        return true;
    }

    bool IsRegistered(StringAtom name) {
        return GetRegisteredTags().contains(name);
    }

    bool Parse(StringView text, Vector<PropertyTag>& tags) {
        auto&& isSpace = [](char symbol) {
            return symbol == ' ' || symbol == '\t' || symbol == '\r' || symbol == '\n';
        };

        auto&& trim = [&isSpace](StringView value) {
            SizeType begin = 0;
            SizeType end = value.size();

            while (begin < end && isSpace(value[begin])) {
                ++begin;
            }

            while (end > begin && isSpace(value[end - 1])) {
                --end;
            }

            return value.substr(begin, end - begin);
        };

        SizeType position = 0;

        while (position < text.size()) {
            const SizeType nameBegin = position;
            while (position < text.size() && text[position] != ',' && text[position] != '(') {
                ++position;
            }

            const StringView name = trim(text.substr(nameBegin, position - nameBegin));
            if (name.empty()) {
                return false;
            }

            StringView argument;
            if (position < text.size() && text[position] == '(') {
                const SizeType argumentBegin = ++position;
                uint32_t depth = 1;

                while (position < text.size() && depth > 0) {
                    if (text[position] == '(') {
                        ++depth;
                    }
                    else if (text[position] == ')') {
                        --depth;
                    }
                    ++position;
                }

                if (depth > 0) {
                    return false;
                }

                argument = trim(text.substr(argumentBegin, position - argumentBegin - 1));

                while (position < text.size() && text[position] != ',') {
                    if (!isSpace(text[position])) {
                        return false;
                    }
                    ++position;
                }
            }

            tags.emplace_back(PropertyTag { StringAtom(name), String(argument) });
            ++position;
        }

        return true;
    }
}
