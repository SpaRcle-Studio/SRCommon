//
// Created by Monika on 02.12.2026.
//

#ifndef SR_ENGINE_UTILS_MATH_SCRIPT_API_H
#define SR_ENGINE_UTILS_MATH_SCRIPT_API_H

#include <Utils/Math/Vector2.h>
#include <Utils/Math/Vector3.h>
#include <Utils/Math/Vector4.h>

/// Операторы математики для скриптов, которых нет в C++ API
namespace SR_MATH_NS::MathScriptApi {
    /// @scriptExtend @scriptOperator(Multiply, Reversed)
    SR_NODISCARD inline FVector2 MultiplyReversed(const FVector2& self, Unit scalar) {
        return self * scalar;
    }

    /// @scriptExtend @scriptOperator(Multiply, Reversed)
    SR_NODISCARD inline FVector3 MultiplyReversed(const FVector3& self, Unit scalar) {
        return self * scalar;
    }

    /// @scriptExtend @scriptOperator(Multiply, Reversed)
    SR_NODISCARD inline FVector4 MultiplyReversed(const FVector4& self, Unit scalar) {
        return self * scalar;
    }
}

#endif //SR_ENGINE_UTILS_MATH_SCRIPT_API_H
