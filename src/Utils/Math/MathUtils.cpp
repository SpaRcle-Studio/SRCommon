//
// Created by Monika on 26.08.2026.
//

#include <Utils/Math/MathUtils.h>

#include <Codegen/MathUtils.generated.hpp>

namespace SR_MATH_NS {
    SR_MAYBE_UNUSED auto&& mathUtilsInstance = MathUtils::Instance();

    FVector2 MathUtils::MultiplyFVector2Float(const FVector2& a, float_t b) const {
        return a * b;
    }

    FVector3 MathUtils::MakeFVector3(float_t x, float_t y, float_t z) const {
        return FVector3(x, y, z);
    }

    FVector3 MathUtils::MultiplyFVector3(const FVector3& a, const FVector3& b) const {
        return a * b;
    }

    FVector3 MathUtils::SumFVector3(const FVector3& a, const FVector3& b) const {
        return a + b;
    }

    FVector3 MathUtils::Normalize(const FVector3& vector3) const {
        return vector3.Normalize();
    }

    float_t MathUtils::Length(const FVector3& vector3) const {
        return vector3.Length();
    }

    FVector3 MathUtils::MultiplyFVector3Float(const FVector3& a, float_t b) const {
        return a * b;
    }

    float_t MathUtils::ClampFloat(float_t value, float_t min, float_t max) const {
        return Clamp(value, min, max);
    }

    float_t MathUtils::DivideFloat(float_t a, float_t b) const {
        return std::fpclassify(b) == FP_ZERO ? 0.f : a / b;
    }

    float_t MathUtils::MapRangeClamped(float_t value, float_t inMin, float_t inMax, float_t outMin, float_t outMax) const {
        if (SR_EQUALS(inMin, inMax)) {
            return outMin;
        }
        const float_t t = Clamp((value - inMin) / (inMax - inMin), 0.f, 1.f);
        return outMin + (outMax - outMin) * t;
    }

    float_t MathUtils::LerpAngle(float_t a, float_t b, float_t t) const {
        return SR_MATH_NS::LerpAngle(a, b, t);
    }

    Quaternion MathUtils::QuaternionFromEulerAngles(float_t pitch, float_t yaw, float_t roll) const {
        return Quaternion::FromEulerAngles(FVector3(pitch, yaw, roll));
    }

    Quaternion MathUtils::SlerpQuaternion(const Quaternion& a, const Quaternion& b, float_t t) const {
        return a.Slerp(b, t);
    }

    Quaternion MathUtils::InverseQuaternion(const Quaternion& q) const {
        return q.Inverse();
    }

    FVector3 MathUtils::MultiplyFVector3Quat(const FVector3& a, const Quaternion& b) const {
        return b * a;
    }
}
