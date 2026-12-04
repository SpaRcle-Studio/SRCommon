//
// Created by Monika on 04.12.2026.
//

#include <Utils/Math/DeterministicMath.h>

namespace SR_MATH_NS::Deterministic {
    /// Cody-Waite: pi/2 = Part1 + Part2 + Part3. У Part1 и Part2 мало значащих бит,
    /// поэтому k * Part1 и k * Part2 точны при |k| < 2^16
    static constexpr float_t PiOver2Part1 = 1.5703125f;
    static constexpr float_t PiOver2Part2 = 4.837512969970703125e-4f;
    static constexpr float_t PiOver2Part3 = 7.54978995489188216e-8f;
    static constexpr float_t TwoOverPi = 0.636619772367581343f;

    /// Минимаксные полиномы Cephes sinf/cosf, |r| <= pi/4
    static float_t SinPolynomial(float_t r) noexcept {
        const float_t z = r * r;
        return r + r * z * (-1.6666654611e-1f + z * (8.3321608736e-3f + z * -1.9515295891e-4f));
    }

    static float_t CosPolynomial(float_t r) noexcept {
        const float_t z = r * r;
        return 1.f - 0.5f * z + z * z * (4.166664568298827e-2f + z * (-1.388731625493765e-3f + z * 2.443315711809948e-5f));
    }

    /// value = k * pi/2 + r, quadrant = k mod 4 (без приведения k к int: при больших value оно переполнялось бы)
    static float_t ReduceToQuadrant(float_t value, int32_t& quadrant) noexcept {
        const float_t k = std::floor(value * TwoOverPi + 0.5f);
        quadrant = static_cast<int32_t>(k - 4.f * std::floor(k * 0.25f));
        return ((value - k * PiOver2Part1) - k * PiOver2Part2) - k * PiOver2Part3;
    }

    float_t Sin(float_t value) noexcept {
        if (!std::isfinite(value)) {
            return std::numeric_limits<float_t>::quiet_NaN();
        }

        int32_t quadrant = 0;
        const float_t r = ReduceToQuadrant(value, quadrant);

        switch (quadrant) {
            case 0: return SinPolynomial(r);
            case 1: return CosPolynomial(r);
            case 2: return -SinPolynomial(r);
            default: return -CosPolynomial(r);
        }
    }

    float_t Cos(float_t value) noexcept {
        if (!std::isfinite(value)) {
            return std::numeric_limits<float_t>::quiet_NaN();
        }

        int32_t quadrant = 0;
        const float_t r = ReduceToQuadrant(value, quadrant);

        switch (quadrant) {
            case 0: return CosPolynomial(r);
            case 1: return -SinPolynomial(r);
            case 2: return -CosPolynomial(r);
            default: return SinPolynomial(r);
        }
    }

    void SinCos(float_t value, float_t& sinValue, float_t& cosValue) noexcept {
        if (!std::isfinite(value)) {
            sinValue = std::numeric_limits<float_t>::quiet_NaN();
            cosValue = sinValue;
            return;
        }

        int32_t quadrant = 0;
        const float_t r = ReduceToQuadrant(value, quadrant);
        const float_t s = SinPolynomial(r);
        const float_t c = CosPolynomial(r);

        switch (quadrant) {
            case 0:
                sinValue = s;
                cosValue = c;
                break;
            case 1:
                sinValue = c;
                cosValue = -s;
                break;
            case 2:
                sinValue = -s;
                cosValue = -c;
                break;
            default:
                sinValue = -c;
                cosValue = s;
                break;
        }
    }
}
