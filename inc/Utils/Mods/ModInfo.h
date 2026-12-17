//
// Created by Monika on 17.12.2026.
//

#ifndef SR_ENGINE_UTILS_MOD_INFO_H
#define SR_ENGINE_UTILS_MOD_INFO_H

#include <Utils/stdInclude.h>
#include <Utils/Types/String.h>
#include <Utils/Types/Vector.h>

namespace SR_UTILS_NS {
    class JsonValueView;

    /// "1", "1.2" или "1.2.3"
    struct SR_COMMON_DLL_API ModVersion {
        uint32_t major = 0;
        uint32_t minor = 0;
        uint32_t patch = 0;

        SR_NODISCARD static bool Parse(StringView text, ModVersion& version);

        /// Меньше нуля - этот старше other, ноль - равны
        SR_NODISCARD int32_t Compare(const ModVersion& other) const noexcept;
        SR_NODISCARD String ToString() const;

        /// condition - условия через пробел, должны выполняться все: ">=1.0 <2.0", "1.2.3"; пусто или "*" - любая версия.
        /// false в isValid - условие не разобрано
        SR_NODISCARD bool Satisfies(StringView condition, bool& isValid) const;
    };

    struct SR_COMMON_DLL_API ModDependency {
        String id;
        String condition;
        /// Мод работает и без неё, но загружается после неё
        bool isOptional = false;
    };

    enum class ModState : uint8_t {
        Active,
        Disabled,
        Failed
    };

    /// Описание мода - mod.json в его папке:
    /// { "id": "my_mod", "name": "My mod", "version": "1.0.0", "description": "", "priority": 0,
    ///   "dependencies": { "base": ">=1.0" }, "optionalDependencies": { "other": "*" }, "conflicts": [ "third" ] }
    struct SR_COMMON_DLL_API ModInfo {
        String id;
        String name;
        String description;
        ModVersion version;
        /// Среди модов, не связанных зависимостями, больший загружается позже и переопределяет остальные
        int32_t priority = 0;
        /// Приоритет из mod.json, priority - с учётом настройки пользователя
        int32_t defaultPriority = 0;
        Vector<ModDependency> dependencies;
        Vector<String> conflicts;

        /// Виртуальный путь папки мода
        String folder;
        bool isWritable = false;

        bool isEnabled = true;
        ModState state = ModState::Active;
        /// Почему мод не загружен (ModState::Failed)
        String error;

        /// false - описание не годится, причина в error
        bool Load(const JsonValueView& manifest);
    };
}

#endif //SR_ENGINE_UTILS_MOD_INFO_H
