//
// Created by Monika on 16.12.2026.
//

#include <Utils/World/WorldWind.h>
#include <Utils/World/WorldShape.h>
#include <Utils/World/FloatingOrigin.h>
#include <Utils/World/Scene.h>
#include <Utils/Types/Time.h>

#include <Codegen/WorldWind.generated.hpp>

namespace SR_UTILS_NS {
    namespace WorldWindNoise {
        /// Арифметика по модулю 289 точна во float: значения не больше 2^24
        static float_t Mod289(float_t x) noexcept {
            return x - std::floor(x * (1.f / 289.f)) * 289.f;
        }

        static float_t Permute(float_t x) noexcept {
            return Mod289((x * 34.f + 10.f) * x);
        }

        static float_t SmoothStep(float_t edge0, float_t edge1, float_t x) noexcept {
            const float_t t = SR_CLAMP01((x - edge0) / (edge1 - edge0));
            return t * t * (3.f - 2.f * t);
        }

        static double_t Wrap(double_t value, double_t period) noexcept {
            return value - std::floor(value / period) * period;
        }

        /// [0, 1], период 289
        static float_t Evaluate(const SR_MATH_NS::FVector3& point) noexcept {
            const SR_MATH_NS::FVector3 cell(std::floor(point.x), std::floor(point.y), std::floor(point.z));
            const SR_MATH_NS::FVector3 f = point - cell;
            const SR_MATH_NS::FVector3 u(f.x * f.x * (3.f - 2.f * f.x), f.y * f.y * (3.f - 2.f * f.y), f.z * f.z * (3.f - 2.f * f.z));

            const float_t x = Mod289(cell.x);
            const float_t y = Mod289(cell.y);
            const float_t z = Mod289(cell.z);

            float_t result = 0.f;
            for (uint32_t i = 0; i < 8; ++i) {
                const float_t dx = (i & 1) ? 1.f : 0.f;
                const float_t dy = (i & 2) ? 1.f : 0.f;
                const float_t dz = (i & 4) ? 1.f : 0.f;

                const float_t weight = (dx > 0.f ? u.x : 1.f - u.x) * (dy > 0.f ? u.y : 1.f - u.y) * (dz > 0.f ? u.z : 1.f - u.z);
                result += weight * Permute(Permute(Permute(x + dx) + y + dy) + z + dz);
            }

            return result / 289.f;
        }
    }

    float_t WindState::GetForce() const noexcept {
        return speed > 0.f ? std::pow(speed / REFERENCE_SPEED, 0.7f) : 0.f;
    }

    float_t WindState::GetGust(const SR_MATH_NS::FVector3& position) const noexcept {
        return WorldWindNoise::SmoothStep(0.25f, 0.75f, WorldWindNoise::Evaluate(position / gustSize - gustOffset));
    }

    SR_MATH_NS::FVector3 WindState::GetVelocity(const SR_MATH_NS::FVector3& position, const SR_MATH_NS::FVector3& up) const noexcept {
        const SR_MATH_NS::FVector3 tangent = direction - up * direction.Dot(up);
        const float_t length = tangent.Length();
        if (speed <= 0.f || length < 1e-4f) {
            return SR_MATH_NS::FVector3();
        }

        const float_t gust = 1.f + (0.5f + GetGust(position) - 1.f) * gustStrength;
        return tangent * (speed * gust / length);
    }

    void WindState::SetTravel(const SR_MATH_NS::Vector3<double_t>& distance, double_t seconds) noexcept {
        travel = distance.Cast<float_t>();

        const double_t size = static_cast<double_t>(gustSize);
        const double_t period = static_cast<double_t>(NOISE_PERIOD);
        gustOffset = SR_MATH_NS::FVector3(
            static_cast<float_t>(WorldWindNoise::Wrap(distance.x / size, period)),
            static_cast<float_t>(WorldWindNoise::Wrap(distance.y / size, period)),
            static_cast<float_t>(WorldWindNoise::Wrap(distance.z / size, period))
        );

        clock = static_cast<float_t>(WorldWindNoise::Wrap(seconds, CLOCK_PERIOD));
    }

    WorldWind::WorldWind()
        : Super()
    { }

    void WorldWind::OnEnable() {
        RegisterWind();
        Super::OnEnable();
    }

    void WorldWind::OnDisable() {
        UnregisterWind();
        Super::OnDisable();
    }

    void WorldWind::OnDestroy() {
        UnregisterWind();
        Super::OnDestroy();
    }

    void WorldWind::RegisterWind() {
        if (m_pRegisteredScene) {
            return;
        }

        if (auto&& pScene = TryGetScene()) {
            pScene->RegisterActiveComponent(this);
            m_pRegisteredScene = pScene;
        }
    }

    void WorldWind::UnregisterWind() {
        if (!m_pRegisteredScene) {
            return;
        }

        m_pRegisteredScene->UnregisterActiveComponent(this);
        m_pRegisteredScene = nullptr;
    }

    void WorldWind::Update(float_t dt) {
        Super::Update(dt);

        const float_t length = m_direction.Length();
        const SR_MATH_NS::FVector3 direction = length > 1e-4f ? m_direction / length : m_state.direction;
        const SR_MATH_NS::FVector3 target = direction * m_speed;

        if (!m_hasVelocity || m_transitionTime <= 0.f) {
            m_velocity = target;
            m_hasVelocity = true;
        }
        else {
            m_velocity += (target - m_velocity) * (1.f - std::exp(-dt * 3.f / m_transitionTime));
        }

        const double_t seconds = static_cast<double_t>(dt);
        m_clock += seconds;
        m_travel = m_travel + m_velocity.Cast<double_t>() * seconds;

        m_state.speed = m_velocity.Length();
        if (m_state.speed > 1e-3f) {
            m_state.direction = m_velocity / m_state.speed;
        }
        m_state.gustStrength = SR_CLAMP01(m_gustStrength);
        m_state.gustSize = SR_MAX(m_gustSize, 1.f);
        m_state.SetTravel(m_travel, m_clock);
    }

    SR_MATH_NS::FVector3 WorldWind::GetVelocityAt(const SR_MATH_NS::FVector3& position) const {
        return FindVelocity(TryGetScene(), m_state, position);
    }

    const WorldWind* WorldWind::Find(const SR_WORLD_NS::Scene* pScene) {
        if (!pScene) {
            return nullptr;
        }

        auto&& winds = pScene->GetActiveComponents<WorldWind>();
        return winds.empty() ? nullptr : static_cast<const WorldWind*>(winds[0]);
    }

    WindState WorldWind::FindState(const SR_WORLD_NS::Scene* pScene) {
        if (auto&& pWind = Find(pScene)) {
            return pWind->GetState();
        }

        WindState state;
        state.direction = SR_MATH_NS::FVector3(1.f, 0.f, 0.35f).Normalized();
        state.speed = WindState::REFERENCE_SPEED;

        const double_t seconds = static_cast<double_t>(SR_HTYPES_NS::Time::Instance().Clock()) / 1000.0;
        state.SetTravel(state.direction.Cast<double_t>() * (static_cast<double_t>(state.speed) * seconds), seconds);
        return state;
    }

    SR_MATH_NS::FVector3 WorldWind::FindVelocity(const SR_WORLD_NS::Scene* pScene, const WindState& state, const SR_MATH_NS::FVector3& position) {
        if (auto&& pShape = WorldShape::Find(pScene, position); pShape && pShape->IsSphere()) {
            return state.GetVelocity(position - pShape->GetCenter(), pShape->GetUp(position));
        }

        const SR_MATH_NS::FVector3 absolute = FloatingOrigin::FindAbsolute(pScene, position).Cast<float_t>();
        return state.GetVelocity(absolute, SR_MATH_NS::FVector3::Up());
    }
}
