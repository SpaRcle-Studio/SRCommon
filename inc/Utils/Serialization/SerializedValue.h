//
// Created by Monika on 03.12.2026.
//

#ifndef SR_ENGINE_UTILS_SERIALIZED_VALUE_H
#define SR_ENGINE_UTILS_SERIALIZED_VALUE_H

#include <Utils/Serialization/Serializable.h>

namespace SR_UTILS_NS {
    /// Значение любого типа, сохраненное в двоичном виде (BinarySerializer). Это копия, а не ссылка: переживает
    /// перезагрузку скриптов, передается между потоками и процессами. Записывает и восстанавливает тот, кто знает
    /// тип значения: скрипты - методами Store и Restore, которые добавляет скриптовая система
    struct SR_COMMON_DLL_API SerializedValue : public Serializable {
        SR_STRUCT()

        /// @method @evaluate
        SR_NODISCARD bool IsEmpty() const noexcept { return m_data.empty(); }
        /// @method @evaluate
        SR_NODISCARD uint32_t GetSize() const noexcept { return static_cast<uint32_t>(m_data.size()); }
        /// @method
        void Clear() noexcept { m_data.clear(); }

        SR_NODISCARD Vector<uint8_t>& GetData() noexcept { return m_data; }
        SR_NODISCARD const Vector<uint8_t>& GetData() const noexcept { return m_data; }

    private:
        Vector<uint8_t> m_data;

    };
}

#endif //SR_ENGINE_UTILS_SERIALIZED_VALUE_H
