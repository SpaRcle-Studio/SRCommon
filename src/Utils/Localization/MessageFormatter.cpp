//
// Created by Monika on 11.12.2026.
//

#include <Utils/Localization/MessageFormatter.h>
#include <Utils/Localization/PluralRules.h>
#include <Utils/Types/StringScriptApi.h>

namespace SR_UTILS_NS::Localization {
    /// Сообщения, ссылающиеся друг на друга по кругу
    static constexpr uint32_t MAX_MESSAGE_DEPTH = 8;

    static bool IsSpace(char symbol) {
        return symbol == ' ' || symbol == '\t' || symbol == '\n' || symbol == '\r';
    }

    static StringView TrimView(StringView text) {
        SizeType begin = 0;
        SizeType end = text.size();
        while (begin < end && IsSpace(text[begin])) {
            ++begin;
        }
        while (end > begin && IsSpace(text[end - 1])) {
            --end;
        }
        return text.substr(begin, end - begin);
    }

    /// Позиция скобки, закрывающей открытую перед begin; npos - нет такой
    static SizeType FindClosing(StringView text, SizeType begin) {
        uint32_t depth = 1;
        for (SizeType i = begin; i < text.size(); ++i) {
            if (text[i] == '\\') {
                ++i;
            }
            else if (text[i] == '{') {
                ++depth;
            }
            else if (text[i] == '}' && --depth == 0) {
                return i;
            }
        }
        return StringView::npos;
    }

    /// Часть до запятой; rest - всё после неё
    static StringView TakePart(StringView& rest) {
        const auto comma = rest.find(',');
        const StringView part = TrimView(rest.substr(0, comma));
        rest = comma == StringView::npos ? StringView() : rest.substr(comma + 1);
        return part;
    }

    /// "name=value,other=@link(name=value)"
    static Vector<MessageArgument> ParseLinkArguments(StringView text) {
        Vector<MessageArgument> arguments;
        uint32_t depth = 0;
        SizeType begin = 0;
        for (SizeType i = 0; i <= text.size(); ++i) {
            if (i < text.size() && (text[i] != ',' || depth > 0)) {
                if (text[i] == '(') {
                    ++depth;
                }
                else if (text[i] == ')' && depth > 0) {
                    --depth;
                }
                continue;
            }

            const StringView part = text.substr(begin, i - begin);
            const auto equals = part.find('=');
            if (equals != StringView::npos) {
                arguments.push_back(MessageArgument { TrimView(part.substr(0, equals)), part.substr(equals + 1) });
            }
            begin = i + 1;
        }
        return arguments;
    }

    MessageFormatter::MessageFormatter(const LocalizationCatalog& catalog, std::span<const MessageArgument> arguments)
        : m_catalog(catalog)
        , m_arguments(arguments)
    { }

    void MessageFormatter::Append(StringView pattern, String& result) {
        AppendText(pattern, StringView(), result);
    }

    void MessageFormatter::AppendText(StringView pattern, StringView number, String& result) {
        if (m_depth >= MAX_MESSAGE_DEPTH) {
            SR_ERROR("MessageFormatter::AppendText() : messages refer to each other: '{}'", pattern);
            return;
        }
        ++m_depth;

        SizeType copied = 0;
        for (SizeType i = 0; i < pattern.size(); ++i) {
            const char symbol = pattern[i];
            const bool isNumber = symbol == '#' && !number.empty();

            if (symbol == '\\' && i + 1 < pattern.size() && (pattern[i + 1] == '{' || pattern[i + 1] == '}' || pattern[i + 1] == '#' || pattern[i + 1] == '\\')) {
                result += pattern.substr(copied, i - copied);
                copied = ++i;
                continue;
            }

            if (symbol != '{' && !isNumber) {
                continue;
            }

            result += pattern.substr(copied, i - copied);
            copied = i;

            if (isNumber) {
                result += FormatNumber(number, -1);
                copied = i + 1;
                continue;
            }

            const auto closing = FindClosing(pattern, i + 1);
            if (closing == StringView::npos) {
                SR_ERROR("MessageFormatter::AppendText() : no closing brace: '{}'", pattern);
                break;
            }

            AppendPlaceholder(pattern.substr(i + 1, closing - i - 1), number, result);
            copied = closing + 1;
            i = closing;
        }

        if (copied < pattern.size()) {
            result += pattern.substr(copied);
        }
        --m_depth;
    }

    void MessageFormatter::AppendPlaceholder(StringView body, StringView number, String& result) {
        StringView rest = body;
        const StringView name = TakePart(rest);
        const StringView type = TakePart(rest);

        if (name.starts_with('@')) {
            AppendMessage(name.substr(1), result);
            return;
        }

        if (!HasArgument(name)) {
            result += '{';
            result += body;
            result += '}';
            return;
        }

        if (type.empty()) {
            AppendValue(name, result);
            return;
        }

        String value;
        AppendValue(name, value);

        if (type == StringView("number")) {
            const StringView precision = TrimView(rest);
            result += FormatNumber(value.ToStringView(), precision.empty() ? -1 : static_cast<int32_t>(StringScriptApi::ToInt(precision, 0)));
        }
        else if (type == StringView("plural") || type == StringView("select")) {
            AppendBranch(value.ToStringView(), type == StringView("plural"), rest, result);
        }
        else {
            SR_ERROR("MessageFormatter::AppendPlaceholder() : unknown type '{}' in '{}'", type, body);
            result += value;
        }
    }

    void MessageFormatter::AppendMessage(StringView id, String& result) {
        if (auto&& pMessage = m_catalog.Find(StringAtom(id))) {
            AppendText(pMessage->ToStringView(), StringView(), result);
        }
        else {
            result += id;
        }
    }

    bool MessageFormatter::HasArgument(StringView name) const {
        const StringView key = name.substr(0, name.find('.'));
        for (auto&& argument : m_arguments) {
            if (argument.name == key) {
                return true;
            }
        }
        return false;
    }

    void MessageFormatter::AppendValue(StringView name, String& result) {
        const auto dot = name.find('.');
        const StringView key = name.substr(0, dot);

        StringView value;
        for (auto&& argument : m_arguments) {
            if (argument.name == key) {
                value = argument.value;
                break;
            }
        }

        if (value.size() < 2 || !value.starts_with('@')) {
            result += value;
            return;
        }

        const StringView id = value.substr(1);
        const StringView form = dot == StringView::npos ? StringView() : name.substr(dot);
        const auto opening = id.find('(');
        if (opening == StringView::npos || id[id.size() - 1] != ')') {
            if (!AppendLink(id, form, result)) {
                result += value;
            }
            return;
        }

        const Vector<MessageArgument> linkArguments = ParseLinkArguments(id.substr(opening + 1, id.size() - opening - 2));
        const std::span<const MessageArgument> outerArguments = m_arguments;
        m_arguments = std::span<const MessageArgument>(linkArguments.data(), linkArguments.size());
        const bool isFound = AppendLink(id.substr(0, opening), form, result);
        m_arguments = outerArguments;
        if (!isFound) {
            result += value;
        }
    }

    bool MessageFormatter::AppendLink(StringView id, StringView form, String& result) {
        if (!form.empty()) {
            String formId(id);
            formId += form;
            if (auto&& pMessage = m_catalog.Find(StringAtom(formId))) {
                AppendText(pMessage->ToStringView(), StringView(), result);
                return true;
            }
        }

        auto&& pMessage = m_catalog.Find(StringAtom(id));
        if (!pMessage) {
            return false;
        }
        AppendText(pMessage->ToStringView(), StringView(), result);
        return true;
    }

    void MessageFormatter::AppendBranch(StringView value, bool isPlural, StringView branches, String& result) {
        StringView category = value;
        if (isPlural) {
            category = GetPluralCategory(m_catalog.GetLanguage().code.ToStringView(), StringScriptApi::ToDouble(value, 0.0));
        }

        StringView selected;
        bool isFound = false;
        bool isExact = false;

        SizeType position = 0;
        while (position < branches.size()) {
            const auto opening = branches.find('{', position);
            if (opening == StringView::npos) {
                break;
            }
            const auto closing = FindClosing(branches, opening + 1);
            if (closing == StringView::npos) {
                break;
            }

            const StringView key = TrimView(branches.substr(position, opening - position));
            const StringView text = branches.substr(opening + 1, closing - opening - 1);
            position = closing + 1;

            if (isPlural && key.starts_with('=') && key.substr(1) == value) {
                selected = text;
                isExact = true;
                isFound = true;
            }
            else if (!isExact && (key == category || (!isFound && key == StringView("other")))) {
                selected = text;
                isFound = true;
            }
        }

        if (!isFound) {
            SR_ERROR("MessageFormatter::AppendBranch() : no branch for '{}' in '{}'", value, branches);
            return;
        }
        AppendText(selected, isPlural ? value : StringView(), result);
    }

    String MessageFormatter::FormatNumber(StringView value, int32_t precision) const {
        if (!StringScriptApi::IsNumber(value)) {
            return String(value);
        }

        const String digits = precision < 0 ? String(value) : StringScriptApi::FromFloat(StringScriptApi::ToDouble(value, 0.0), static_cast<uint32_t>(std::min(precision, 9)));
        const StringView text = digits.ToStringView();
        auto&& language = m_catalog.GetLanguage();

        String result;
        const auto point = text.find('.');
        const SizeType integerEnd = point == StringView::npos ? text.size() : point;
        for (SizeType i = 0; i < integerEnd; ++i) {
            const SizeType left = integerEnd - i;
            if (i > 0 && left % 3 == 0 && text[i - 1] >= '0' && text[i - 1] <= '9') {
                result += language.groupSeparator;
            }
            result += text[i];
        }

        if (point != StringView::npos) {
            result += language.decimalSeparator;
            result += text.substr(point + 1);
        }
        return result;
    }
}
