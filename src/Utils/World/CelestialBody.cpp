//
// Created by Monika on 29.11.2026.
//

#include <Utils/World/CelestialBody.h>
#include <Utils/World/Scene.h>
#include <Utils/ECS/GameObject.h>
#include <Utils/ECS/Transform.h>

#include <Codegen/CelestialBody.generated.hpp>

namespace SR_UTILS_NS {
    CelestialBody::CelestialBody()
        : Super()
    { }

    void CelestialBody::OnEnable() {
        RegisterBody();
        Super::OnEnable();
    }

    void CelestialBody::OnDisable() {
        UnregisterBody();
        Super::OnDisable();
    }

    void CelestialBody::OnDestroy() {
        UnregisterBody();
        Super::OnDestroy();
    }

    void CelestialBody::RegisterBody() {
        if (m_pRegisteredScene) {
            return;
        }

        if (auto&& pScene = TryGetScene()) {
            pScene->RegisterActiveComponent(this);
            m_pRegisteredScene = pScene;
        }
    }

    void CelestialBody::UnregisterBody() {
        if (!m_pRegisteredScene) {
            return;
        }

        m_pRegisteredScene->UnregisterActiveComponent(this);
        m_pRegisteredScene = nullptr;
    }

    CelestialBody* CelestialBody::GetParentBody() const noexcept {
        auto&& pParent = m_parent.GetRaw();
        return pParent != this ? pParent : nullptr;
    }

    void CelestialBody::SetParentBody(const SR_HTYPES_NS::Ref<CelestialBody>& pParent) {
        m_parent = EntityRef<CelestialBody>();
        if (pParent) {
            m_parent.SetEntityId(pParent->GetEntityId());
        }
    }

    const CelestialBody* CelestialBody::GetRootBody() const noexcept {
        constexpr uint32_t maxDepth = 32;

        const CelestialBody* pRoot = this;
        for (uint32_t depth = 0; depth < maxDepth; ++depth) {
            auto&& pParent = pRoot->GetParentBody();
            if (!pParent) {
                break;
            }
            pRoot = pParent;
        }

        return pRoot;
    }

    SR_MATH_NS::Vector3<double_t> CelestialBody::GetAbsolutePosition(double_t time) const {
        return GetAbsolutePosition(time, 0);
    }

    SR_MATH_NS::Vector3<double_t> CelestialBody::GetAbsolutePosition(double_t time, uint32_t depth) const {
        /// цикл в цепочке родителей (ошибка данных сцены) не должен уводить в бесконечную рекурсию
        constexpr uint32_t maxDepth = 32;

        auto&& pParent = GetParentBody();
        if (!pParent || depth >= maxDepth) {
            return SR_MATH_NS::Vector3<double_t>(0.0, 0.0, 0.0);
        }

        return pParent->GetAbsolutePosition(time, depth + 1) + GetOrbitPosition(time);
    }

    SR_MATH_NS::Vector3<double_t> CelestialBody::GetOrbitPosition(double_t time) const {
        auto&& pParent = GetParentBody();
        if (!pParent || m_semiMajorAxis <= 0.0) {
            return SR_MATH_NS::Vector3<double_t>(0.0, 0.0, 0.0);
        }

        const double_t semiMajorAxis = m_semiMajorAxis;
        const double_t eccentricity = SR_CLAMP(m_eccentricity, 0.0, 0.99);
        const double_t meanMotion = std::sqrt(SR_MAX(pParent->GetGravitationalParameter(), 0.0) / (semiMajorAxis * semiMajorAxis * semiMajorAxis));

        /// fmod до сложения с фазой: за годы игры n*t растет, а синусам нужен малый аргумент
        const double_t meanAnomaly = std::fmod(meanMotion * time, 2.0 * SR_PI) + SR_RAD(m_meanAnomaly);
        const double_t eccentricAnomaly = SolveEccentricAnomaly(meanAnomaly, eccentricity);

        /// -sin по Z: движение по орбите в ту же сторону, что и положительный поворот вокруг Y (суточное вращение)
        const SR_MATH_NS::Vector3<double_t> orbitPlane(
            semiMajorAxis * (std::cos(eccentricAnomaly) - eccentricity),
            0.0,
            -semiMajorAxis * std::sqrt(1.0 - eccentricity * eccentricity) * std::sin(eccentricAnomaly)
        );

        SR_MATH_NS::Vector3<double_t> position = RotateY(orbitPlane, SR_RAD(m_periapsisArgument));
        position = RotateX(position, SR_RAD(m_inclination));
        position = RotateY(position, SR_RAD(m_ascendingNode));

        return position;
    }

    SR_MATH_NS::Vector3<double_t> CelestialBody::BodyToInertial(const SR_MATH_NS::Vector3<double_t>& vector, double_t time) const {
        return RotateY(RotateX(RotateY(vector, GetRotationAngle(time)), SR_RAD(m_axialTilt)), GetPrecessionAngle(time));
    }

    SR_MATH_NS::Vector3<double_t> CelestialBody::InertialToBody(const SR_MATH_NS::Vector3<double_t>& vector, double_t time) const {
        return RotateY(RotateX(RotateY(vector, -GetPrecessionAngle(time)), -SR_RAD(m_axialTilt)), -GetRotationAngle(time));
    }

    SR_MATH_NS::FVector4 CelestialBody::GetBodyToInertialQuaternion(double_t time) const {
        const double_t halfTilt = SR_RAD(m_axialTilt) * 0.5;
        /// Произведение поворотов Y(прецессия) * X(наклон) * Y(вращение): углы вокруг Y входят суммой и разностью
        const double_t halfSum = (GetPrecessionAngle(time) + GetRotationAngle(time)) * 0.5;
        const double_t halfDifference = (GetPrecessionAngle(time) - GetRotationAngle(time)) * 0.5;

        const double_t sinX = std::sin(halfTilt);
        const double_t cosX = std::cos(halfTilt);

        return SR_MATH_NS::FVector4(
            static_cast<float_t>(sinX * std::cos(halfDifference)),
            static_cast<float_t>(cosX * std::sin(halfSum)),
            static_cast<float_t>(-sinX * std::sin(halfDifference)),
            static_cast<float_t>(cosX * std::cos(halfSum))
        );
    }

    double_t CelestialBody::GetSphereOfInfluence() const {
        auto&& pParent = GetParentBody();
        if (!pParent) {
            return std::numeric_limits<double_t>::infinity();
        }

        if (m_semiMajorAxis <= 0.0 || pParent->GetGravitationalParameter() <= 0.0) {
            return 0.0;
        }

        return m_semiMajorAxis * std::pow(SR_MAX(m_gravitationalParameter, 0.0) / pParent->GetGravitationalParameter(), 0.4);
    }

    GameObject* CelestialBody::GetSurfaceObject() const noexcept {
        return m_surface.GetRaw();
    }

    GameObject* CelestialBody::GetOrientedObject() const noexcept {
        if (auto&& pObject = m_orientedObject.GetRaw()) {
            return pObject;
        }
        return GetGameObject().Get();
    }

    SR_MATH_NS::FVector3 CelestialBody::GetSceneCenter() const {
        if (auto&& pSurface = GetSurfaceObject()) {
            if (auto&& pTransform = pSurface->GetTransform()) {
                return pTransform->GetMatrix().GetTranslate();
            }
        }

        if (auto&& pTransform = GetTransform()) {
            return pTransform->GetMatrix().GetTranslate();
        }

        return SR_MATH_NS::FVector3();
    }

    double_t CelestialBody::GetOrbitalPeriod() const {
        auto&& pParent = GetParentBody();
        if (!pParent || m_semiMajorAxis <= 0.0 || pParent->GetGravitationalParameter() <= 0.0) {
            return 0.0;
        }

        return 2.0 * SR_PI * std::sqrt(m_semiMajorAxis * m_semiMajorAxis * m_semiMajorAxis / pParent->GetGravitationalParameter());
    }

    double_t CelestialBody::GetStarOrbitPeriod() const {
        constexpr uint32_t maxDepth = 32;

        const CelestialBody* pBody = this;
        for (uint32_t depth = 0; depth < maxDepth; ++depth) {
            auto&& pParent = pBody->GetParentBody();
            if (!pParent || !pParent->GetParentBody()) {
                break;
            }
            pBody = pParent;
        }

        return pBody->GetOrbitalPeriod();
    }

    double_t CelestialBody::GetSeasonPeriod() const {
        const double_t frequency = std::abs(GetFrequency(GetStarOrbitPeriod()) - GetFrequency(m_precessionPeriod));
        return frequency > 0.0 ? 1.0 / frequency : 0.0;
    }

    double_t CelestialBody::GetSolarDay() const {
        const double_t frequency = std::abs(GetFrequency(m_rotationPeriod) - GetFrequency(GetStarOrbitPeriod()));
        return frequency > 0.0 ? 1.0 / frequency : 0.0;
    }

    SR_MATH_NS::FVector3 CelestialBody::GetBodyStarDirectionAt(double_t time) const {
        auto&& pStar = GetRootBody();
        if (pStar == this) {
            return SR_MATH_NS::FVector3();
        }

        const SR_MATH_NS::Vector3<double_t> toStar = pStar->GetAbsolutePosition(time) - GetAbsolutePosition(time);
        const double_t distance = toStar.Length();
        if (distance <= 0.0) {
            return SR_MATH_NS::FVector3();
        }

        return InertialToBody(toStar / distance, time).Cast<float_t>();
    }

    float_t CelestialBody::GetAngularRadius() const noexcept {
        if (m_observerDistance <= m_radius) {
            return static_cast<float_t>(SR_PI * 0.5);
        }

        return static_cast<float_t>(std::asin(m_radius / m_observerDistance));
    }

    void CelestialBody::SetObserverState(const SR_MATH_NS::FVector3& direction, double_t distance, const SR_MATH_NS::FVector3& starDirection) noexcept {
        m_observerDirection = direction;
        m_observerDistance = distance;
        m_starDirection = starDirection;
    }

    double_t CelestialBody::GetRotationAngle(double_t time) const {
        /// Период вращения - относительно звёзд, поэтому поворот самой оси из него вычитается
        return GetPeriodicAngle(time, m_rotationPeriod) + SR_RAD(m_rotationPhase) - GetPrecessionAngle(time);
    }

    double_t CelestialBody::GetPrecessionAngle(double_t time) const {
        return GetPeriodicAngle(time, m_precessionPeriod);
    }

    double_t CelestialBody::GetPeriodicAngle(double_t time, double_t period) {
        if (SR_EQUALS(period, 0.0)) {
            return 0.0;
        }

        const double_t turns = time / period;
        return (turns - std::floor(turns)) * 2.0 * SR_PI;
    }

    double_t CelestialBody::GetFrequency(double_t period) {
        return SR_EQUALS(period, 0.0) ? 0.0 : 1.0 / period;
    }

    SR_MATH_NS::Vector3<double_t> CelestialBody::RotateX(const SR_MATH_NS::Vector3<double_t>& vector, double_t angle) {
        const double_t sinAngle = std::sin(angle);
        const double_t cosAngle = std::cos(angle);

        return SR_MATH_NS::Vector3<double_t>(
            vector.x,
            vector.y * cosAngle - vector.z * sinAngle,
            vector.y * sinAngle + vector.z * cosAngle
        );
    }

    SR_MATH_NS::Vector3<double_t> CelestialBody::RotateY(const SR_MATH_NS::Vector3<double_t>& vector, double_t angle) {
        const double_t sinAngle = std::sin(angle);
        const double_t cosAngle = std::cos(angle);

        return SR_MATH_NS::Vector3<double_t>(
            vector.x * cosAngle + vector.z * sinAngle,
            vector.y,
            -vector.x * sinAngle + vector.z * cosAngle
        );
    }

    double_t CelestialBody::SolveEccentricAnomaly(double_t meanAnomaly, double_t eccentricity) {
        if (eccentricity <= 0.0) {
            return meanAnomaly;
        }

        /// Ньютон для E - e*sin(E) = M; при большом e старт с pi сходится надежнее
        double_t eccentricAnomaly = eccentricity < 0.8 ? meanAnomaly : SR_PI;
        for (uint32_t i = 0; i < 16; ++i) {
            const double_t delta = (eccentricAnomaly - eccentricity * std::sin(eccentricAnomaly) - meanAnomaly)
                / (1.0 - eccentricity * std::cos(eccentricAnomaly));
            eccentricAnomaly -= delta;
            if (std::abs(delta) < 1e-12) {
                break;
            }
        }

        return eccentricAnomaly;
    }
}
