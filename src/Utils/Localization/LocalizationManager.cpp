//
// Created by innerviewer on 2024-03-17.
//

#include <Utils/Localization/LocalizationManager.h>
#include <Utils/Common/SubscriptionMessage.h>
#include <Utils/Events/Broadcaster.h>
#include <Utils/FileSystem/VFS.h>
#include <Utils/Platform/Platform.h>
#include <Utils/Profile/TracyContext.h>
#include <Utils/Resources/ResourceManager.h>
#include <Utils/Serialization/JsonValue.h>

#include <Codegen/LocalizationManager.generated.hpp>

namespace SR_UTILS_NS {
    bool LocalizationManager::Init(StringView folder) {
        SR_TRACY_ZONE;

        {
            std::unique_lock lock(m_dataMutex);
            m_folder = Path(folder);
            if (!LoadLanguages()) {
                return false;
            }
            LoadCatalogs(ChooseLanguage(StringAtom()));
        }

        SubscribeToFiles();
        NotifyChanged();
        return true;
    }

    void LocalizationManager::SetLanguage(const String& code) {
        SR_TRACY_ZONE;

        {
            std::unique_lock lock(m_dataMutex);
            if (m_languages.empty()) {
                return;
            }

            const StringAtom language = ChooseLanguage(StringAtom(code));
            if (language == m_catalog.GetLanguage().code) {
                return;
            }
            LoadCatalogs(language);
        }

        NotifyChanged();
    }

    String LocalizationManager::GetLanguage() const {
        std::shared_lock lock(m_dataMutex);
        return String(m_catalog.GetLanguage().code);
    }

    uint32_t LocalizationManager::GetLanguagesCount() const {
        std::shared_lock lock(m_dataMutex);
        return static_cast<uint32_t>(m_languages.size());
    }

    String LocalizationManager::GetLanguageCode(uint32_t index) const {
        std::shared_lock lock(m_dataMutex);
        return index < m_languages.size() ? String(m_languages[index].code) : String();
    }

    String LocalizationManager::GetLanguageName(uint32_t index) const {
        std::shared_lock lock(m_dataMutex);
        return index < m_languages.size() ? m_languages[index].name : String();
    }

    void LocalizationManager::Reload() {
        SR_TRACY_ZONE;

        {
            std::unique_lock lock(m_dataMutex);
            if (m_folder.empty() || !LoadLanguages()) {
                return;
            }
            LoadCatalogs(ChooseLanguage(m_catalog.GetLanguage().code));
        }

        NotifyChanged();
    }

    bool LocalizationManager::Has(StringView id) const {
        std::shared_lock lock(m_dataMutex);
        return !id.empty() && m_catalog.Find(StringAtom(id));
    }

    String LocalizationManager::Format(StringView id, std::span<const Localization::MessageArgument> arguments) const {
        if (id.empty()) {
            return String();
        }

        const StringAtom atom(id);
        {
            std::shared_lock lock(m_dataMutex);
            if (auto&& pMessage = m_catalog.Find(atom)) {
                String result;
                Localization::MessageFormatter(m_catalog, arguments).Append(pMessage->ToStringView(), result);
                return result;
            }
        }

        std::lock_guard lock(m_missingMutex);
        if (!m_missing.contains(atom)) {
            m_missing.insert(atom);
            SR_WARN("LocalizationManager::Format() : no message '{}'", id);
        }
        return String(id);
    }

    void LocalizationManager::OnSingletonDestroy() {
        m_fileSubscriptions.clear();
        m_updateSubscription.Reset();
        Singleton<LocalizationManager>::OnSingletonDestroy();
    }

    Path LocalizationManager::GetFolder() const {
        return ResourceManager::Instance().GetResPath().Concat(m_folder);
    }

    const Localization::LanguageInfo* LocalizationManager::FindLanguage(StringAtom code) const {
        for (auto&& language : m_languages) {
            if (language.code == code) {
                return &language;
            }
        }
        return nullptr;
    }

    StringAtom LocalizationManager::ChooseLanguage(StringAtom code) const {
        if (FindLanguage(code)) {
            return code;
        }
        const StringAtom system(SR_PLATFORM_NS::GetSystemLanguage());
        return FindLanguage(system) ? system : m_fallback;
    }

    bool LocalizationManager::LoadLanguages() {
        Vector<VFSLayerFile> files;
        VFS::Instance().ReadLayers(GetFolder().Concat("Languages.json").ToStringView(), files);

        Vector<Localization::LanguageInfo> languages;
        StringAtom fallback;

        for (auto&& file : files) {
            JsonValue document;
            String error;
            if (!document.TryParse(file.data.ToStringView(), error)) {
                SR_ERROR("LocalizationManager::LoadLanguages() : '{}': {}", file.source, error);
                continue;
            }
            ReadLanguages(document.View(), languages);
            if (document.View().Contains("fallback")) {
                fallback = document.View()["fallback"].GetString();
            }
        }

        if (languages.empty() || fallback.empty()) {
            SR_ERROR("LocalizationManager::LoadLanguages() : '{}/Languages.json' needs \"languages\" and \"fallback\"", m_folder);
            return false;
        }

        m_languages = std::move(languages);
        m_fallback = fallback;
        if (!FindLanguage(m_fallback)) {
            SR_ERROR("LocalizationManager::LoadLanguages() : there is no fallback language '{}'", m_fallback);
            m_languages.clear();
            return false;
        }
        return true;
    }

    void LocalizationManager::ReadLanguages(const JsonValueView& root, Vector<Localization::LanguageInfo>& languages) {
        for (auto&& entry : root["languages"]) {
            if (!entry.Contains("code")) {
                SR_ERROR("LocalizationManager::LoadLanguages() : a language without \"code\"");
                continue;
            }

            Localization::LanguageInfo language;
            language.code = entry["code"].GetString();
            language.name = entry.Contains("name") ? entry["name"].GetString() : entry["code"].GetString();
            if (entry.Contains("decimal")) {
                language.decimalSeparator = entry["decimal"].GetString();
            }
            if (entry.Contains("group")) {
                language.groupSeparator = entry["group"].GetString();
            }

            auto&& pExisting = languages.find_if([&language](const Localization::LanguageInfo& other) {
                return other.code == language.code;
            });
            if (pExisting != languages.end()) {
                *pExisting = std::move(language);
            }
            else {
                languages.emplace_back(std::move(language));
            }
        }
    }

    void LocalizationManager::LoadCatalogs(StringAtom code) {
        SR_TRACY_ZONE;

        const Path folder = GetFolder();
        m_catalog.SetFallback(nullptr);
        m_catalog.Load(*FindLanguage(code), folder.Concat(code.ToStringView()).ToStringView());

        m_fallbackCatalog.Clear();
        if (code != m_fallback) {
            m_fallbackCatalog.Load(*FindLanguage(m_fallback), folder.Concat(m_fallback.ToStringView()).ToStringView());
            m_catalog.SetFallback(&m_fallbackCatalog);
            ReportMissingTranslations();
        }

        {
            std::lock_guard lock(m_missingMutex);
            m_missing.clear();
        }

        SR_LOG("LocalizationManager::LoadCatalogs() : language '{}', {} messages", code, m_catalog.GetMessages().size());
    }

    void LocalizationManager::ReportMissingTranslations() const {
        static constexpr uint32_t MAX_REPORTED = 20;

        uint32_t count = 0;
        String ids;
        for (auto&& message : m_fallbackCatalog.GetMessages()) {
            if (m_catalog.GetMessages().contains(message.first)) {
                continue;
            }
            if (++count <= MAX_REPORTED) {
                ids += "\n\t";
                ids += message.first;
            }
        }

        if (count > 0) {
            SR_WARN("LocalizationManager::ReportMissingTranslations() : {} messages are not translated to '{}':{}", count, m_catalog.GetLanguage().code, ids);
        }
    }

    void LocalizationManager::NotifyChanged() {
        ++m_revision;
        Broadcaster::Instance().Broadcast(Events::EVENT_ON_LANGUAGE_CHANGED_ID);
    }

    void LocalizationManager::SubscribeToFiles() {
        if (m_updateSubscription.IsValid()) {
            return;
        }

        auto&& pWatcher = ResourceManager::Instance().GetFileSystemWatcher();
        if (!pWatcher) {
            return;
        }

        for (auto&& event : { FileSystemWatcher::MODIFIED_EVENT_ID, FileSystemWatcher::ADDED_EVENT_ID, FileSystemWatcher::DELETED_EVENT_ID, FileSystemWatcher::MOVED_EVENT_ID }) {
            m_fileSubscriptions.emplace_back(pWatcher->Subscribe(event, [this](const SubscriptionMessage& message) {
                OnFileChanged(message.GetPathRef(FileSystemWatcher::FILE_MSG_ID));
            }));
        }

        m_updateSubscription = Broadcaster::Instance().Subscribe(Events::EVENT_ON_ENGINE_UPDATE_ID, [this](auto&&) {
            if (m_isReloadRequested.exchange(false)) {
                Reload();
            }
        });
    }

    void LocalizationManager::OnFileChanged(const Path& path) {
        if (path.GetExtensionView() != StringView("json")) {
            return;
        }

        Path virtualPath = path;
        VFS::Instance().UnResolvePath(virtualPath);
        virtualPath.Normalize();

        std::shared_lock lock(m_dataMutex);
        if (virtualPath.ToStringView().contains(m_folder.ToStringView())) {
            m_isReloadRequested = true;
        }
    }
}
