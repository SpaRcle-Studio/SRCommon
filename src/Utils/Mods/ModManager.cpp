//
// Created by Monika on 17.12.2026.
//

#include <Utils/Mods/ModManager.h>
#include <Utils/Mods/ModResolver.h>
#include <Utils/Common/Hashes.h>
#include <Utils/FileSystem/DirectoryVFSBackend.h>
#include <Utils/FileSystem/FileSystem.h>
#include <Utils/FileSystem/RedirectVFSBackend.h>
#include <Utils/FileSystem/VFS.h>
#include <Utils/Platform/Platform.h>
#include <Utils/Profile/TracyContext.h>
#include <Utils/Resources/ResourceManager.h>
#include <Utils/Serialization/JsonValue.h>

#include <Codegen/ModManager.generated.hpp>

namespace SR_UTILS_NS {
    /// Выше ресурсов проекта, ниже кеша
    static constexpr int32_t MOD_MOUNT_PRIORITY = 150;

    void ModManager::Init(const Path& folder, const Path& extraFolder, bool isLoadingAllowed) {
        SR_TRACY_ZONE;

        m_folder = folder;
        m_isLoadingAllowed = isLoadingAllowed;
        m_mods.clear();
        m_signature.clear();

        if (folder.empty()) {
            return;
        }

        VFS::Instance().Hide(folder.ToStringView());

        Discover(folder, true);
        Discover(SR_PLATFORM_NS::GetApplicationUserDataDirectory().Concat("Mods"), false);
        if (!extraFolder.empty()) {
            if (!VFS::Instance().HaveMount(extraFolder.ToStringView())) {
                VFS::Instance().Mount(extraFolder.ToStringView(), new ReadOnlyDirectoryVFSBackend(extraFolder.ToStringView()), 0);
            }
            Discover(extraFolder, false);
        }
        LoadSettings();

        for (auto&& mod : m_mods) {
            if (mod.state == ModState::Active && (!mod.isEnabled || !isLoadingAllowed)) {
                mod.state = ModState::Disabled;
            }
        }

        ModResolver::Resolve(m_mods);
        MountMods();

        for (auto&& mod : m_mods) {
            if (mod.state == ModState::Active) {
                m_signature += m_signature.empty() ? "" : ", ";
                m_signature += "{} {}"_format(mod.id, mod.version.ToString());
            }
            else if (mod.state == ModState::Failed) {
                SR_ERROR("ModManager::Init() : the mod \"{}\" ({}) is not loaded: {}", mod.id, mod.folder, mod.error);
            }
        }
        SR_INFO("ModManager::Init() : loaded mods: {}", m_signature.empty() ? StringView("none") : m_signature.ToStringView());
    }

    void ModManager::Discover(const Path& folder, bool isWritable) {
        Vector<String> folders;
        VFS::Instance().Enumerate(folder.ToStringView(), [&folders](const VFSEntry& entry) {
            if (entry.type == FSItemType::Folder) {
                folders.emplace_back(entry.relativePath);
            }
        }, false, false);

        String text;
        for (auto&& modFolder : folders) {
            const Path manifestPath = Path(modFolder).Concat("mod.json");
            if (!VFS::Instance().IsFileExists(manifestPath.ToStringView())) {
                SR_WARN("ModManager::Discover() : \"{}\" has no mod.json", modFolder);
                continue;
            }

            ModInfo mod;
            mod.folder = modFolder;
            mod.isWritable = isWritable;

            JsonValue manifest;
            if (!FileSystem::ReadFile(manifestPath, text) || !manifest.TryParse(text.ToStringView(), mod.error)
                || manifest.View().GetKind() != JsonValueKind::Object)
            {
                mod.error = mod.error.empty() ? String("mod.json is not an object") : mod.error;
                mod.state = ModState::Failed;
            }
            else if (!mod.Load(manifest.View())) {
                mod.state = ModState::Failed;
            }

            if (mod.id.empty()) {
                mod.id = Path(modFolder).GetBaseNameAndExt();
                mod.name = mod.id;
            }
            if (Find(mod.id) >= 0 && mod.state == ModState::Active) {
                mod.error = "a mod with the same id is already found";
                mod.state = ModState::Failed;
            }
            m_mods.emplace_back(std::move(mod));
        }
    }

    void ModManager::LoadSettings() {
        const Path path = GetSettingsPath();
        String text;
        if (!VFS::Instance().IsFileExists(path.ToStringView()) || !FileSystem::ReadFile(path, text)) {
            return;
        }

        JsonValue settings;
        String error;
        if (!settings.TryParse(text.ToStringView(), error)) {
            SR_ERROR("ModManager::LoadSettings() : \"{}\": {}", path, error);
            return;
        }

        const JsonValueView mods = settings.View()["mods"];
        for (auto&& mod : m_mods) {
            if (!mods || !mods.Contains(mod.id.ToStringView())) {
                continue;
            }
            const JsonValueView entry = mods[mod.id.ToStringView()];
            if (entry.Contains("enabled")) {
                mod.isEnabled = entry["enabled"].GetBool();
            }
            if (entry.Contains("priority")) {
                mod.priority = static_cast<int32_t>(entry["priority"].GetInt());
            }
        }
    }

    bool ModManager::SaveSettings() const {
        SR_TRACY_ZONE;

        JsonValue mods;
        mods.MakeObject();
        for (auto&& mod : m_mods) {
            /// только отличия от mod.json: записанный приоритет закрыл бы тот, что появится в новой версии мода
            if (mod.isEnabled && mod.priority == mod.defaultPriority) {
                continue;
            }

            JsonValue entry;
            JsonValue value;
            entry.MakeObject();
            value.SetBool(mod.isEnabled);
            bool isSet = entry.Set("enabled", value);
            if (mod.priority != mod.defaultPriority) {
                value.SetInt(mod.priority);
                isSet = entry.Set("priority", value) && isSet;
            }
            if (!mods.Set(mod.id.ToStringView(), entry) || !isSet) {
                return false;
            }
        }

        JsonValue settings;
        settings.MakeObject();
        return settings.Set("mods", mods) && VFS::Instance().WriteFileAtomic(GetSettingsPath().ToStringView(), settings.View().ToJson().ToStringView());
    }

    void ModManager::MountMods() const {
        /// среди точек с равным приоритетом старше та, что смонтирована раньше
        for (SizeType i = m_mods.size(); i > 0; --i) {
            if (m_mods[i - 1].state == ModState::Active) {
                MountMod(m_mods[i - 1]);
            }
        }
    }

    void ModManager::MountMod(const ModInfo& mod) const {
        const Path resources = Path(mod.folder).Concat("Resources");

        auto&& pSource = VFS::Instance().FindBackend(resources.ToStringView());
        if (!pSource) {
            SR_WARN("ModManager::MountMod() : the mod \"{}\" has no folder Resources", mod.id);
            return;
        }

        IVFSBackend* pBackend = nullptr;
        if (dynamic_cast<DirectoryVFSBackend*>(pSource)) {
            String physicalPath;
            pSource->ResolveVirtualPath(resources.ToStringView(), physicalPath);
            if (mod.isWritable && pSource->WriteSupports()) {
                pBackend = new DirectoryVFSBackend(physicalPath.ToStringView());
            }
            else {
                pBackend = new ReadOnlyDirectoryVFSBackend(physicalPath.ToStringView());
            }
        }
        else {
            pBackend = new RedirectVFSBackend(pSource, resources.ToStringView());
        }

        VFS::Instance().MountOverlay(ResourceManager::Instance().GetResPath().ToStringView(), pBackend, MOD_MOUNT_PRIORITY);
    }

    Path ModManager::GetSettingsPath() {
        return SR_PLATFORM_NS::GetApplicationUserDataDirectory().Concat("mods.json");
    }

    uint32_t ModManager::GetSignatureHash() const noexcept {
        if (m_signature.empty()) {
            return 0;
        }
        const uint64_t hash = FNV1AAppendBytes(SR_FNV_OFFSET_BASIS, reinterpret_cast<const unsigned char*>(m_signature.data()), m_signature.size());
        return static_cast<uint32_t>(hash ^ (hash >> 32));
    }

    int32_t ModManager::Find(const String& id) const {
        for (uint32_t i = 0; i < m_mods.size(); ++i) {
            if (m_mods[i].id == id) {
                return static_cast<int32_t>(i);
            }
        }
        return -1;
    }

    String ModManager::GetId(uint32_t index) const {
        return index < m_mods.size() ? m_mods[index].id : String();
    }

    String ModManager::GetName(uint32_t index) const {
        return index < m_mods.size() ? m_mods[index].name : String();
    }

    String ModManager::GetDescription(uint32_t index) const {
        return index < m_mods.size() ? m_mods[index].description : String();
    }

    String ModManager::GetVersion(uint32_t index) const {
        return index < m_mods.size() ? m_mods[index].version.ToString() : String();
    }

    String ModManager::GetError(uint32_t index) const {
        return index < m_mods.size() ? m_mods[index].error : String();
    }

    bool ModManager::IsActive(uint32_t index) const {
        return index < m_mods.size() && m_mods[index].state == ModState::Active;
    }

    bool ModManager::IsEnabled(uint32_t index) const {
        return index < m_mods.size() && m_mods[index].isEnabled;
    }

    int32_t ModManager::GetPriority(uint32_t index) const {
        return index < m_mods.size() ? m_mods[index].priority : 0;
    }

    void ModManager::SetEnabled(uint32_t index, bool isEnabled) {
        if (index < m_mods.size()) {
            m_mods[index].isEnabled = isEnabled;
        }
    }

    void ModManager::SetPriority(uint32_t index, int32_t priority) {
        if (index < m_mods.size()) {
            m_mods[index].priority = priority;
        }
    }
}
