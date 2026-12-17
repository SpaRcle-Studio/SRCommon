//
// Created by Monika on 11.12.2026.
//

#include <Utils/Localization/LocalizationCatalog.h>
#include <Utils/FileSystem/VFS.h>
#include <Utils/Profile/TracyContext.h>
#include <Utils/Serialization/JsonValue.h>

namespace SR_UTILS_NS::Localization {
    bool LocalizationCatalog::Load(const LanguageInfo& language, StringView folder) {
        SR_TRACY_ZONE;

        Clear();
        m_language = language;

        Vector<VFSLayerFile> files;
        VFS::Instance().ReadLayers(folder, files);

        /// повтор сообщения - ошибка только внутри одного слоя: следующий переопределяет тексты предыдущих
        LocalizationCatalog layer;
        for (SizeType i = 0; i < files.size(); ++i) {
            if (files[i].path.ends_with(".json")) {
                layer.AddMessages(files[i].data.ToStringView(), files[i].source.ToStringView());
            }
            if (i + 1 < files.size() && files[i + 1].layer == files[i].layer) {
                continue;
            }
            for (auto&& message : layer.m_messages) {
                m_messages[message.first] = message.second;
            }
            layer.Clear();
        }

        if (m_messages.empty()) {
            SR_ERROR("LocalizationCatalog::Load() : no messages in '{}'", folder);
            return false;
        }
        return true;
    }

    void LocalizationCatalog::Clear() {
        m_messages.clear();
    }

    bool LocalizationCatalog::AddMessages(StringView json, StringView source) {
        JsonValue document;
        String error;
        if (!document.TryParse(json, error)) {
            SR_ERROR("LocalizationCatalog::AddMessages() : '{}': {}", source, error);
            return false;
        }

        if (document.View().GetKind() != JsonValueKind::Object) {
            SR_ERROR("LocalizationCatalog::AddMessages() : '{}': the root is not an object", source);
            return false;
        }

        String prefix;
        AddObject(document.View(), prefix, source);
        return true;
    }

    void LocalizationCatalog::AddObject(const JsonValueView& object, String& prefix, StringView source) {
        const auto prefixSize = prefix.size();

        for (auto it = object.begin(); it != object.end(); ++it) {
            const JsonValueView value = *it;
            prefix += it.key();

            const auto kind = value.GetKind();
            if (kind == JsonValueKind::Object) {
                prefix += '.';
                AddObject(value, prefix, source);
            }
            else if (kind == JsonValueKind::String) {
                const StringAtom id(prefix);
                if (m_messages.contains(id)) {
                    SR_WARN("LocalizationCatalog::AddObject() : '{}': message '{}' is already defined", source, prefix);
                }
                m_messages[id] = value.GetString();
            }
            else {
                SR_WARN("LocalizationCatalog::AddObject() : '{}': '{}' is neither a string nor an object", source, prefix);
            }

            prefix.resize(prefixSize);
        }
    }

    const String* LocalizationCatalog::Find(StringAtom id) const {
        auto&& pIt = m_messages.find(id);
        if (pIt != m_messages.end()) {
            return &pIt->second;
        }
        return m_pFallback ? m_pFallback->Find(id) : nullptr;
    }
}
