//
// Created by innerviewer on 2024-03-17.
//
#ifndef SR_ENGINE_LOCALIZATIONMANAGER_H
#define SR_ENGINE_LOCALIZATIONMANAGER_H

#include <Utils/Common/Singleton.h>
#include <Utils/Common/Subscription.h>
#include <Utils/FileSystem/Path.h>
#include <Utils/Localization/MessageFormatter.h>
#include <Utils/TypeTraits/SRClass.h>
#include <Utils/Types/Set.h>

namespace SR_UTILS_NS {
    /// Язык текстов игры. Папка локализации проекта (ProjectSettings::localizationFolder):
    /// Languages.json - { "fallback": "en", "languages": [ { "code": "en", "name": "English", "decimal": ".", "group": "," } ] }
    /// и по папке с *.json на язык (LocalizationCatalog). Сообщение, которого нет в языке, берётся из fallback.
    /// О смене языка и перезагрузке файлов сообщает Events::EVENT_ON_LANGUAGE_CHANGED_ID.
    /// @noCopyable @noMovable
    class SR_COMMON_DLL_API LocalizationManager : public Singleton<LocalizationManager>, public SRClass {
        SR_REGISTER_SINGLETON(LocalizationManager)
        SR_CLASS()
    public:
        /// folder - путь от ресурсов. Язык - системный, если он есть в Languages.json, иначе fallback
        bool Init(StringView folder);

        /// Пустой или неизвестный код - системный язык, если он есть, иначе fallback
        /// @method
        void SetLanguage(const String& code);
        /// @method @evaluate
        SR_NODISCARD String GetLanguage() const;
        /// @method @evaluate
        SR_NODISCARD uint32_t GetLanguagesCount() const;
        /// @method @evaluate
        SR_NODISCARD String GetLanguageCode(uint32_t index) const;
        /// Название языка на нём самом
        /// @method @evaluate
        SR_NODISCARD String GetLanguageName(uint32_t index) const;

        /// Заново читает файлы языков
        /// @method
        void Reload();

        SR_NODISCARD bool Has(StringView id) const;
        /// Нет такого сообщения - сам id
        SR_NODISCARD String Format(StringView id, std::span<const Localization::MessageArgument> arguments = {}) const;

        /// Растёт при каждой смене текстов
        SR_NODISCARD uint32_t GetRevision() const noexcept { return m_revision.load(); }

    protected:
        void OnSingletonDestroy() override;

    private:
        /// Языки всех слоёв ресурсов: мод может добавить свой
        bool LoadLanguages();
        static void ReadLanguages(const JsonValueView& root, Vector<Localization::LanguageInfo>& languages);
        void LoadCatalogs(StringAtom code);
        void ReportMissingTranslations() const;
        void NotifyChanged();

        void SubscribeToFiles();
        void OnFileChanged(const Path& path);

        SR_NODISCARD const Localization::LanguageInfo* FindLanguage(StringAtom code) const;
        SR_NODISCARD StringAtom ChooseLanguage(StringAtom code) const;
        SR_NODISCARD Path GetFolder() const;

    private:
        mutable std::shared_mutex m_dataMutex;

        Path m_folder;
        StringAtom m_fallback;
        Vector<Localization::LanguageInfo> m_languages;

        Localization::LocalizationCatalog m_catalog;
        Localization::LocalizationCatalog m_fallbackCatalog;
        std::atomic<uint32_t> m_revision = 0;

        mutable std::mutex m_missingMutex;
        mutable Set<StringAtom> m_missing;

        /// события файлов приходят из потока наблюдателя, перезагрузка - в обновлении движка
        std::atomic<bool> m_isReloadRequested = false;
        Vector<Subscription> m_fileSubscriptions;
        Subscription m_updateSubscription;

    };
}

#endif //SR_ENGINE_LOCALIZATIONMANAGER_H
