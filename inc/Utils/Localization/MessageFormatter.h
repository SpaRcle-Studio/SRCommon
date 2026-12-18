//
// Created by Monika on 11.12.2026.
//

#ifndef SR_ENGINE_UTILS_MESSAGE_FORMATTER_H
#define SR_ENGINE_UTILS_MESSAGE_FORMATTER_H

#include <Utils/Localization/LocalizationCatalog.h>

namespace SR_UTILS_NS::Localization {
    /// Значение "@id" - ссылка на сообщение: подставляется его перевод. "@id(name=value,other=@link)" - сообщение со своими
    /// значениями, внешних оно не видит
    struct MessageArgument {
        StringView name;
        StringView value;
    };

    /// Подстановки в сообщении (подмножество ICU MessageFormat):
    /// {name} - значение; {name.form} - форма ссылки "@id", сообщение "id.form", а без него само "id";
    /// {@id} - другое сообщение с теми же значениями;
    /// {name, number} и {name, number, 1} - число с разделителями языка и заданным числом знаков;
    /// {name, plural, =0{...} one{...} few{...} many{...} other{...}} - по числу, # внутри ветки - само число;
    /// {name, select, key{...} other{...}} - по значению.
    /// \{ \} \# \\ - сами символы. Неизвестная подстановка остаётся в тексте как есть.
    class SR_COMMON_DLL_API MessageFormatter {
    public:
        MessageFormatter(const LocalizationCatalog& catalog, std::span<const MessageArgument> arguments);

        void Append(StringView pattern, String& result);

    private:
        void AppendText(StringView pattern, StringView number, String& result);
        void AppendPlaceholder(StringView body, StringView number, String& result);
        void AppendMessage(StringView id, String& result);
        void AppendValue(StringView name, String& result);
        /// form - с точкой, пусто - само сообщение. false - сообщения id нет
        bool AppendLink(StringView id, StringView form, String& result);
        void AppendBranch(StringView value, bool isPlural, StringView branches, String& result);

        SR_NODISCARD bool HasArgument(StringView name) const;
        /// precision < 0 - знаков столько, сколько в самом числе
        SR_NODISCARD String FormatNumber(StringView value, int32_t precision) const;

    private:
        const LocalizationCatalog& m_catalog;
        std::span<const MessageArgument> m_arguments;
        uint32_t m_depth = 0;

    };
}

#endif //SR_ENGINE_UTILS_MESSAGE_FORMATTER_H
