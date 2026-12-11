//
// Created by Monika on 11.12.2026.
//

#include <Utils/Localization/LocalizationScriptApi.h>
#include <Utils/Localization/LocalizationManager.h>

namespace SR_UTILS_NS::LocalizationScriptApi {
    String Get(StringView id) {
        return LocalizationManager::Instance().Format(id);
    }

    String Get(StringView id, StringView name0, StringView value0) {
        const std::array<Localization::MessageArgument, 1> arguments = {{ { name0, value0 } }};
        return LocalizationManager::Instance().Format(id, arguments);
    }

    String Get(StringView id, StringView name0, StringView value0, StringView name1, StringView value1) {
        const std::array<Localization::MessageArgument, 2> arguments = {{ { name0, value0 }, { name1, value1 } }};
        return LocalizationManager::Instance().Format(id, arguments);
    }

    String Get(StringView id, StringView name0, StringView value0, StringView name1, StringView value1, StringView name2, StringView value2) {
        const std::array<Localization::MessageArgument, 3> arguments = {{ { name0, value0 }, { name1, value1 }, { name2, value2 } }};
        return LocalizationManager::Instance().Format(id, arguments);
    }

    String Get(StringView id, StringView name0, StringView value0, StringView name1, StringView value1, StringView name2, StringView value2, StringView name3, StringView value3) {
        const std::array<Localization::MessageArgument, 4> arguments = {{ { name0, value0 }, { name1, value1 }, { name2, value2 }, { name3, value3 } }};
        return LocalizationManager::Instance().Format(id, arguments);
    }

    bool Has(StringView id) {
        return LocalizationManager::Instance().Has(id);
    }

    uint32_t GetRevision() {
        return LocalizationManager::Instance().GetRevision();
    }
}
