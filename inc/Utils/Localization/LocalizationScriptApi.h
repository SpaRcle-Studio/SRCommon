//
// Created by Monika on 11.12.2026.
//

#ifndef SR_ENGINE_UTILS_LOCALIZATION_SCRIPT_API_H
#define SR_ENGINE_UTILS_LOCALIZATION_SCRIPT_API_H

#include <Utils/Types/String.h>

/// Тексты игры на выбранном языке (LocalizationManager). Значения подстановок - пары "имя, значение",
/// значение "@id" - ссылка на другое сообщение (MessageFormatter).
namespace SR_UTILS_NS::LocalizationScriptApi {
    /// @script @scriptNamespace(Localization)
    SR_COMMON_DLL_API String Get(StringView id);
    /// @script @scriptNamespace(Localization)
    SR_COMMON_DLL_API String Get(StringView id, StringView name0, StringView value0);
    /// @script @scriptNamespace(Localization)
    SR_COMMON_DLL_API String Get(StringView id, StringView name0, StringView value0, StringView name1, StringView value1);
    /// @script @scriptNamespace(Localization)
    SR_COMMON_DLL_API String Get(StringView id, StringView name0, StringView value0, StringView name1, StringView value1, StringView name2, StringView value2);
    /// @script @scriptNamespace(Localization)
    SR_COMMON_DLL_API String Get(StringView id, StringView name0, StringView value0, StringView name1, StringView value1, StringView name2, StringView value2, StringView name3, StringView value3);

    /// @script @scriptNamespace(Localization)
    SR_COMMON_DLL_API bool Has(StringView id);
    /// Растёт при смене языка: по ней обновляют тексты, которые собраны заранее
    /// @script @scriptNamespace(Localization)
    SR_COMMON_DLL_API uint32_t GetRevision();
}

#endif //SR_ENGINE_UTILS_LOCALIZATION_SCRIPT_API_H
