//
// Created by Monika on 05.12.2026.
//

#ifndef SR_ENGINE_UTILS_TYPES_OPTIONAL_UTILS_H
#define SR_ENGINE_UTILS_TYPES_OPTIONAL_UTILS_H

#include <Utils/Reflection/Value.h>
#include <Utils/Common/Singleton.h>

namespace SR_UTILS_NS {
    /// @noCopyable @noMovable
    class OptionalUtils : public Singleton<OptionalUtils>, public SRClass {
        SR_REGISTER_SINGLETON(OptionalUtils)
        SR_CLASS()
    public:
        /// @method @evaluate @dontPack
        Reflection::Value GetValue(const Reflection::Value& value) const;
        /// @method @evaluate
        bool HasValue(const Reflection::Value& value) const;

    };
}

#endif //SR_ENGINE_UTILS_TYPES_OPTIONAL_UTILS_H
