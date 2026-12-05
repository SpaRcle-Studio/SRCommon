//
// Created by Monika on 05.12.2026.
//

#include <Utils/Types/OptionalUtils.h>

#include <Codegen/OptionalUtils.generated.hpp>

namespace SR_UTILS_NS {
    SR_MAYBE_UNUSED_VAR OptionalUtils::Instance();

    Reflection::Value OptionalUtils::GetValue(const Reflection::Value& value) const {
        return value.AsOptional().CopyValue();
    }

    bool OptionalUtils::HasValue(const Reflection::Value& value) const {
        return value.AsOptional().HasValue();
    }
}
