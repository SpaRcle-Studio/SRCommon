//
// Created by Monika on 11.12.2026.
//

#ifndef SR_ENGINE_UTILS_LOCALIZATION_CATALOG_H
#define SR_ENGINE_UTILS_LOCALIZATION_CATALOG_H

#include <Utils/Types/String.h>
#include <Utils/Types/StringAtom.h>
#include <Utils/Types/FlatHashMap.h>

namespace SR_UTILS_NS {
    class JsonValueView;
}

namespace SR_UTILS_NS::Localization {
    struct LanguageInfo {
        /// Код языка, он же имя папки каталога: "en", "ru"
        StringAtom code;
        /// Название на самом языке
        String name;
        String decimalSeparator = ".";
        String groupSeparator = " ";
    };

    /// Сообщения одного языка: все *.json папки языка во всех слоях ресурсов (VFS::ReadLayers), старший слой
    /// переопределяет сообщения младших. Вложенные объекты соединяются точкой:
    /// { "menu": { "quit": "..." } } - сообщение "menu.quit".
    class SR_COMMON_DLL_API LocalizationCatalog {
    public:
        using Messages = SR_HTYPES_NS::FlatHashMap<StringAtom, String>;

    public:
        /// folder - виртуальный путь папки языка
        bool Load(const LanguageInfo& language, StringView folder);
        void Clear();

        /// Сообщения json добавляются к уже загруженным; source - имя для сообщений об ошибках
        bool AddMessages(StringView json, StringView source);

        void SetLanguage(const LanguageInfo& language) { m_language = language; }
        /// Где искать сообщение, которого нет в этом каталоге; каталог должен жить не меньше этого
        void SetFallback(const LocalizationCatalog* pFallback) { m_pFallback = pFallback; }

        SR_NODISCARD const LanguageInfo& GetLanguage() const noexcept { return m_language; }
        SR_NODISCARD const Messages& GetMessages() const noexcept { return m_messages; }
        SR_NODISCARD const String* Find(StringAtom id) const;

    private:
        void AddObject(const JsonValueView& object, String& prefix, StringView source);

    private:
        LanguageInfo m_language;
        Messages m_messages;
        const LocalizationCatalog* m_pFallback = nullptr;

    };
}

#endif //SR_ENGINE_UTILS_LOCALIZATION_CATALOG_H
