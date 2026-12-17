//
// Created by Monika on 01.03.2026.
//

#include <Utils/Platform/MessageBox.h>

namespace SR_PLATFORM_NS {
    MessageBoxResultType ShowMessageBox(
        SR_UTILS_NS::StringView title,
        SR_UTILS_NS::StringView message,
        MessageBoxType type,
        MessageBoxIconType iconType,
        MessageBoxDefaultButtonType defaultButtonType
    ) {
        // Emscripten does not support message boxes now
        return MessageBoxResultType::Cancel;
    }
}