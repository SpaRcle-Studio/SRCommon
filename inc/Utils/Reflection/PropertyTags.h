//
// Created by Monika on 03.12.2026.
//

#ifndef SR_ENGINE_UTILS_REFLECTION_PROPERTY_TAGS_H
#define SR_ENGINE_UTILS_REFLECTION_PROPERTY_TAGS_H

#include <Utils/Reflection/Property.h>

/// Теги свойств (Property::GetTags) из кода и метаданных скриптов. Имена тегов объявляют системы, которые их читают,
/// и регистрируют при статической инициализации: незарегистрированный тег в скрипте - скорее всего опечатка
namespace SR_UTILS_NS::Reflection::PropertyTags {
    SR_COMMON_DLL_API bool Register(StringAtom name);
    SR_NODISCARD SR_COMMON_DLL_API bool IsRegistered(StringAtom name);

    /// "a, b(1, 2), c": аргумент тега - в скобках, со вложенными скобками. false - пустое имя или незакрытая скобка,
    /// разобранное до ошибки остается в tags
    SR_COMMON_DLL_API bool Parse(StringView text, Vector<PropertyTag>& tags);
}

#endif //SR_ENGINE_UTILS_REFLECTION_PROPERTY_TAGS_H
