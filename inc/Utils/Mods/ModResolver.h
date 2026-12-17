//
// Created by Monika on 17.12.2026.
//

#ifndef SR_ENGINE_UTILS_MOD_RESOLVER_H
#define SR_ENGINE_UTILS_MOD_RESOLVER_H

#include <Utils/Mods/ModInfo.h>

namespace SR_UTILS_NS {
    /// Порядок загрузки модов: мод - после всех своих зависимостей, остальные - по возрастанию приоритета, затем по id.
    /// Следующий в порядке переопределяет предыдущих. Мод без нужной зависимости, с конфликтом или в цикле не загружается,
    /// как и все, кто от него зависит.
    class SR_COMMON_DLL_API ModResolver {
    public:
        /// Ставит модам state и error и располагает их в порядке загрузки, незагруженные - в конце по id
        static void Resolve(Vector<ModInfo>& mods);

    private:
        /// -1 - такого среди загружаемых нет
        SR_NODISCARD static int32_t FindActive(const Vector<ModInfo>& mods, const String& id);
        /// false - отбрасывать больше некого
        static bool RejectBroken(Vector<ModInfo>& mods);
        /// false - найден цикл зависимостей, его моды отброшены и порядок нужно строить заново
        static bool Sort(Vector<ModInfo>& mods, Vector<uint32_t>& order);
    };
}

#endif //SR_ENGINE_UTILS_MOD_RESOLVER_H
