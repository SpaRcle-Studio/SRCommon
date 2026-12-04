//
// Created by Monika on 04.12.2026.
//

#ifndef SR_ENGINE_UTILS_DETERMINISTICMATH_H
#define SR_ENGINE_UTILS_DETERMINISTICMATH_H

#include <Utils/Math/Mathematics.h>

/// Результат совпадает до бита на любом компиляторе и платформе: только корректно округляемые операции IEEE,
/// без libm (sin/cos разных CRT расходятся в последних битах). Требует сборки без FMA-контракции (-ffp-contract=off).
/// Точность ~1 ULP при |value| < 10^4, дальше падает, но остаётся детерминированной.
namespace SR_MATH_NS::Deterministic {
    SR_NODISCARD SR_COMMON_DLL_API float_t Sin(float_t value) noexcept;
    SR_NODISCARD SR_COMMON_DLL_API float_t Cos(float_t value) noexcept;
    SR_COMMON_DLL_API void SinCos(float_t value, float_t& sinValue, float_t& cosValue) noexcept;
}

#endif //SR_ENGINE_UTILS_DETERMINISTICMATH_H
