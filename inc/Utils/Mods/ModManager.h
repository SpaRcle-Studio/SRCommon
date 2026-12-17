//
// Created by Monika on 17.12.2026.
//

#ifndef SR_ENGINE_UTILS_MOD_MANAGER_H
#define SR_ENGINE_UTILS_MOD_MANAGER_H

#include <Utils/Common/Singleton.h>
#include <Utils/FileSystem/Path.h>
#include <Utils/Mods/ModInfo.h>
#include <Utils/TypeTraits/SRClass.h>

namespace SR_UTILS_NS {
    /// Моды игры: папки с mod.json и своей папкой Resources, которая монтируется поверх ресурсов игры.
    /// Моды игры лежат в ProjectSettings::modsFolder, моды пользователя - в папке Mods его данных и в папке --extra-mods
    /// (только чтение).
    /// Порядок загрузки - ModResolver: файл следующего мода закрывает файл предыдущего с тем же путём, а данные,
    /// которые читают все слои (JsonValue::LoadLayeredResource, локализация), складываются в этом порядке.
    /// Что включено и приоритеты хранит mods.json в данных пользователя, изменения действуют после перезапуска.
    /// @noCopyable @noMovable
    class SR_COMMON_DLL_API ModManager : public Singleton<ModManager>, public SRClass {
        SR_REGISTER_SINGLETON(ModManager)
        SR_CLASS()
    public:
        /// folder - виртуальная папка модов игры, пусто - модов нет. Точки монтирования ресурсов уже должны быть на месте.
        /// extraFolder - ещё одна папка модов на диске, пусто - нет. isLoadingAllowed false - моды только перечисляются
        void Init(const Path& folder, const Path& extraFolder, bool isLoadingAllowed);

        SR_NODISCARD const Vector<ModInfo>& GetMods() const noexcept { return m_mods; }
        /// Папка модов игры, пусто - модов нет
        SR_NODISCARD const Path& GetFolder() const noexcept { return m_folder; }

        /// false - игра запущена без модов (--no-mods)
        /// @method @evaluate
        SR_NODISCARD bool IsLoadingAllowed() const noexcept { return m_isLoadingAllowed; }

        /// Число найденных модов: первые - загруженные в порядке загрузки
        /// @method @evaluate
        SR_NODISCARD uint32_t GetCount() const noexcept { return static_cast<uint32_t>(m_mods.size()); }
        /// -1 - нет такого мода
        /// @method @evaluate
        SR_NODISCARD int32_t Find(const String& id) const;
        /// @method @evaluate
        SR_NODISCARD String GetId(uint32_t index) const;
        /// @method @evaluate
        SR_NODISCARD String GetName(uint32_t index) const;
        /// @method @evaluate
        SR_NODISCARD String GetDescription(uint32_t index) const;
        /// @method @evaluate
        SR_NODISCARD String GetVersion(uint32_t index) const;
        /// Почему мод не загружен, пусто - загружен или выключен
        /// @method @evaluate
        SR_NODISCARD String GetError(uint32_t index) const;
        /// @method @evaluate
        SR_NODISCARD bool IsActive(uint32_t index) const;
        /// Настройка, а не состояние: включённый мод может не загрузиться
        /// @method @evaluate
        SR_NODISCARD bool IsEnabled(uint32_t index) const;
        /// @method @evaluate
        SR_NODISCARD int32_t GetPriority(uint32_t index) const;

        /// @method
        void SetEnabled(uint32_t index, bool isEnabled);
        /// @method
        void SetPriority(uint32_t index, int32_t priority);
        /// @method
        bool SaveSettings() const;

        /// Загруженные моды с версиями по порядку: "base 1.0.0, my_mod 2.1.0". Одинаковы у процессов с одинаковыми данными
        /// @method @evaluate
        SR_NODISCARD const String& GetSignature() const noexcept { return m_signature; }
        /// 0 - модов нет
        SR_NODISCARD uint32_t GetSignatureHash() const noexcept;

    private:
        void Discover(const Path& folder, bool isWritable);
        void LoadSettings();
        void MountMods() const;
        void MountMod(const ModInfo& mod) const;

        SR_NODISCARD static Path GetSettingsPath();

    private:
        Path m_folder;
        Vector<ModInfo> m_mods;
        String m_signature;
        bool m_isLoadingAllowed = true;

    };
}

#endif //SR_ENGINE_UTILS_MOD_MANAGER_H
