//
// Created by Monika on 29.11.2026.
//

#include <Utils/World/CelestialSystem.h>
#include <Utils/World/Scene.h>
#include <Utils/ECS/GameObject.h>
#include <Utils/ECS/Transform.h>
#include <Utils/Types/GameClock.h>

#include <Codegen/CelestialSystem.generated.hpp>

namespace SR_UTILS_NS {
    CelestialSystem::CelestialSystem()
        : Super()
    { }

    void CelestialSystem::OnEnable() {
        RegisterSystem();
        Super::OnEnable();
    }

    void CelestialSystem::OnDisable() {
        UnregisterSystem();
        Super::OnDisable();
    }

    void CelestialSystem::OnDestroy() {
        UnregisterSystem();
        Super::OnDestroy();
    }

    void CelestialSystem::RegisterSystem() {
        if (m_pRegisteredScene) {
            return;
        }

        auto&& pScene = TryGetScene();
        if (!pScene) {
            return;
        }

        if (auto&& pActive = pScene->GetActiveComponent<CelestialSystem>(); pActive && pActive != this) {
            SR_WARN("CelestialSystem::RegisterSystem() : scene already has an active celestial system, the new one is ignored!");
            return;
        }

        pScene->RegisterActiveComponent(this);
        m_pRegisteredScene = pScene;
    }

    void CelestialSystem::UnregisterSystem() {
        if (!m_pRegisteredScene) {
            return;
        }

        m_pRegisteredScene->UnregisterActiveComponent(this);
        m_pRegisteredScene = nullptr;
    }

    void CelestialSystem::Update(const SR_MATH_NS::FVector3& observerPosition, float_t dt, bool isRunning) {
        if (!m_pRegisteredScene || !observerPosition.IsFinite()) {
            return;
        }

        SR_TRACY_ZONE;

        if (!isRunning && m_simulateInEditMode) {
            m_universeTime += static_cast<double_t>(dt) * static_cast<double_t>(m_editTimeScale);
        }

        const double_t time = GetUniverseTime();
        const double_t previousTime = m_hasLastUniverseTime ? m_lastUniverseTime : time;
        m_lastUniverseTime = time;
        m_hasLastUniverseTime = true;

        if (isRunning) {
            KeepFreeObjectsInertial(previousTime, time);
        }

        /// Смена опорного тела сохраняет инерциальные позиции, поэтому наблюдатель считается один раз - до неё
        const SR_MATH_NS::Vector3<double_t> observerInertial = SceneToInertial(GetReferenceBody(), observerPosition, time);

        if (isRunning) {
            if (m_autoReference) {
                if (auto&& pDominant = FindDominantBody(observerInertial, time); pDominant && pDominant != GetReferenceBody()) {
                    SwitchReference(pDominant, time);
                }
            }

            /// В редакторе поверхности не переключаются: включенность сохраняется со сценой
            SyncSurfaces();
        }

        auto&& pReference = GetReferenceBody();
        m_skyRotation = HasRotatingAxes(pReference) ? pReference->GetBodyToInertialQuaternion(time) : SR_MATH_NS::FVector4(0.f, 0.f, 0.f, 1.f);

        m_referenceStarDirection = SR_MATH_NS::FVector3();
        if (pReference && pReference->GetRootBody() != pReference) {
            const SR_MATH_NS::Vector3<double_t> toStar = pReference->GetRootBody()->GetAbsolutePosition(time) - pReference->GetAbsolutePosition(time);
            const double_t starDistance = toStar.Length();
            if (starDistance > 0.0) {
                m_referenceStarDirection = InertialDirectionToScene(pReference, toStar / starDistance, time);
            }
        }

        for (auto&& pComponent : m_pRegisteredScene->GetActiveComponents<CelestialBody>()) {
            /// У опорного тела тоже: оно может быть излучающим, его свет нужен
            auto&& pBody = static_cast<CelestialBody*>(pComponent);
            const SR_MATH_NS::Vector3<double_t> bodyPosition = pBody->GetAbsolutePosition(time);
            SR_MATH_NS::Vector3<double_t> toBody = bodyPosition - observerInertial;
            const double_t distance = toBody.Length();
            if (distance <= 0.0) {
                pBody->SetObserverState(SR_MATH_NS::FVector3(), 0.0, SR_MATH_NS::FVector3());
                continue;
            }

            SR_MATH_NS::Vector3<double_t> toStar(0.0, 0.0, 0.0);
            if (auto&& pStar = pBody->GetRootBody(); pStar != pBody) {
                toStar = pStar->GetAbsolutePosition(time) - bodyPosition;
                const double_t starDistance = toStar.Length();
                toStar = starDistance > 0.0 ? toStar / starDistance : SR_MATH_NS::Vector3<double_t>(0.0, 0.0, 0.0);
            }

            const SR_MATH_NS::FVector3 direction = InertialDirectionToScene(pReference, toBody / distance, time);
            pBody->SetObserverState(direction, distance, InertialDirectionToScene(pReference, toStar, time));

            if (pBody->IsOrientToObserver()) {
                OrientToObserver(pBody, direction);
            }
        }
    }

    double_t CelestialSystem::GetUniverseTime() const noexcept {
        return GetUniverseTimeAt(SR_HTYPES_NS::GameClock::Instance().GetTime());
    }

    void CelestialSystem::SetUniverseTime(double_t time) noexcept {
        m_universeTime = time - SR_HTYPES_NS::GameClock::Instance().GetTime();
    }

    void CelestialSystem::SwitchReference(CelestialBody* pBody) {
        SwitchReference(pBody, GetUniverseTime());
    }

    bool CelestialSystem::SwitchReferenceByName(StringAtom bodyName) {
        if (!m_pRegisteredScene) {
            return false;
        }

        if (auto&& pBody = FindBody(bodyName)) {
            SwitchReference(pBody, GetUniverseTime());
            return true;
        }

        SR_WARN("CelestialSystem::SwitchReferenceByName() : body \"{}\" not found!", bodyName.ToStringView());
        return false;
    }

    void CelestialSystem::SetReferenceBody(const SR_HTYPES_NS::Ref<CelestialBody>& pBody) {
        m_referenceBody = EntityRef<CelestialBody>();
        if (pBody) {
            m_referenceBody.SetEntityId(pBody->GetEntityId());
        }
        if (m_pRegisteredScene) {
            SyncSurfaces();
        }
    }

    CelestialBody* CelestialSystem::FindBody(StringAtom bodyName) const {
        if (!m_pRegisteredScene) {
            return nullptr;
        }

        for (auto&& pComponent : m_pRegisteredScene->GetActiveComponents<CelestialBody>()) {
            auto&& pBody = static_cast<CelestialBody*>(pComponent);
            auto&& pGameObject = pBody->GetGameObject();
            if (pGameObject && pGameObject->GetName() == bodyName) {
                return pBody;
            }
        }

        return nullptr;
    }

    SR_HTYPES_NS::Ref<CelestialBody> CelestialSystem::FindBodyByName(StringAtom bodyName) const {
        return FindBody(bodyName);
    }

    SR_MATH_NS::Vector3<double_t> CelestialSystem::SceneToBody(const CelestialBody* pBody, const SR_MATH_NS::FVector3& point) const {
        auto&& pReference = GetReferenceBody();
        if (pBody == pReference) {
            return (point - GetReferenceCenter()).CastToDouble();
        }

        const double_t time = GetUniverseTime();
        const SR_MATH_NS::Vector3<double_t> offset = SceneToInertial(pReference, point, time) - pBody->GetAbsolutePosition(time);
        return HasRotatingAxes(pBody) ? pBody->InertialToBody(offset, time) : offset;
    }

    SR_MATH_NS::FVector3 CelestialSystem::BodyToScene(const CelestialBody* pBody, const SR_MATH_NS::Vector3<double_t>& point) const {
        auto&& pReference = GetReferenceBody();
        if (pBody == pReference) {
            return GetReferenceCenter() + point.Cast<float_t>();
        }

        const double_t time = GetUniverseTime();
        return InertialToScene(pReference, pBody->GetAbsolutePosition(time) + SceneDirectionToInertial(pBody, point, time), time);
    }

    SR_MATH_NS::Quaternion CelestialSystem::SceneToBodyRotation(const CelestialBody* pBody, const SR_MATH_NS::Quaternion& rotation) const {
        auto&& pReference = GetReferenceBody();
        return pBody == pReference ? rotation : ConvertRotation(pReference, pBody, rotation, GetUniverseTime());
    }

    SR_MATH_NS::Quaternion CelestialSystem::BodyToSceneRotation(const CelestialBody* pBody, const SR_MATH_NS::Quaternion& rotation) const {
        auto&& pReference = GetReferenceBody();
        return pBody == pReference ? rotation : ConvertRotation(pBody, pReference, rotation, GetUniverseTime());
    }

    SR_MATH_NS::FVector3 CelestialSystem::GetReferenceCenter() const {
        auto&& pReference = GetReferenceBody();
        return pReference ? pReference->GetSceneCenter() : SR_MATH_NS::FVector3();
    }

    double_t CelestialSystem::GetReferenceRadius() const {
        auto&& pReference = GetReferenceBody();
        return pReference ? pReference->GetRadius() : 0.0;
    }

    void CelestialSystem::SwitchReference(CelestialBody* pBody, double_t time) {
        auto&& pOld = GetReferenceBody();
        if (!m_pRegisteredScene || !pBody || pBody == pOld) {
            return;
        }

        SR_TRACY_ZONE;

        /// Скорости физических тел не пересчитываются
        for (auto&& pObject : m_pRegisteredScene->GetRootSceneObjects()) {
            auto&& pTransform = GetFreeObjectTransform(pObject.Get());
            if (!pTransform) {
                continue;
            }

            const SR_MATH_NS::Quaternion rotation = pTransform->GetGlobalRotation();
            const SR_MATH_NS::FVector3 forward = InertialDirectionToScene(pBody, SceneDirectionToInertial(pOld, rotation * SR_MATH_NS::FVector3::Forward(), time), time);
            const SR_MATH_NS::FVector3 up = InertialDirectionToScene(pBody, SceneDirectionToInertial(pOld, rotation * SR_MATH_NS::FVector3::Up(), time), time);
            const SR_MATH_NS::Vector3<double_t> position = SceneToInertial(pOld, pTransform->GetMatrix().GetTranslate(), time);

            pTransform->SetGlobalTranslation(InertialToScene(pBody, position, time));
            pTransform->SetGlobalRotation(MakeRotation(forward, up));
        }

        m_referenceBody.SetEntityId(pBody->GetEntityId());
        SyncSurfaces();

        const StringAtom oldName = pOld && pOld->GetGameObject() ? pOld->GetGameObject()->GetName() : StringAtom("none");
        const StringAtom newName = pBody->GetGameObject() ? pBody->GetGameObject()->GetName() : StringAtom("none");
        SR_LOG("CelestialSystem::SwitchReference() : reference body changed: \"{}\" -> \"{}\"", oldName.ToStringView(), newName.ToStringView());
    }

    void CelestialSystem::KeepFreeObjectsInertial(double_t previousTime, double_t time) const {
        auto&& pReference = GetReferenceBody();
        if (!HasRotatingAxes(pReference) || pReference->GetRadius() <= 0.0 || SR_EQUALS(previousTime, time)) {
            return;
        }

        SR_TRACY_ZONE;

        const SR_MATH_NS::FVector3 center = pReference->GetSceneCenter();
        const double_t radius = pReference->GetRadius();
        const double_t corotationAltitude = static_cast<double_t>(SR_MAX(m_corotationAltitude, 0.f));

        for (auto&& pObject : m_pRegisteredScene->GetRootSceneObjects()) {
            auto&& pTransform = GetFreeObjectTransform(pObject.Get());
            if (!pTransform) {
                continue;
            }

            const SR_MATH_NS::Vector3<double_t> offset = (pTransform->GetMatrix().GetTranslate() - center).CastToDouble();

            double_t weight = 1.0;
            if (corotationAltitude > 0.0) {
                const double_t altitude = offset.Length() / radius - 1.0;
                const double_t t = SR_CLAMP((altitude - corotationAltitude) / corotationAltitude, 0.0, 1.0);
                weight = t * t * (3.0 - 2.0 * t);
            }

            if (weight <= 0.0) {
                continue;
            }

            /// Частичный вес - доля поворота тела за кадр, на которую объект отстает от его осей
            const double_t objectTime = previousTime + (time - previousTime) * weight;

            const SR_MATH_NS::Quaternion rotation = pTransform->GetGlobalRotation();
            auto&& toNewAxes = [pReference, previousTime, objectTime](const SR_MATH_NS::Vector3<double_t>& vector) {
                return pReference->InertialToBody(pReference->BodyToInertial(vector, previousTime), objectTime);
            };

            const SR_MATH_NS::FVector3 forward = toNewAxes((rotation * SR_MATH_NS::FVector3::Forward()).CastToDouble()).Cast<float_t>();
            const SR_MATH_NS::FVector3 up = toNewAxes((rotation * SR_MATH_NS::FVector3::Up()).CastToDouble()).Cast<float_t>();

            /// Приращением, а не новой позицией: смещение от центра бывает в десятки миллионов, во float это единицы метров
            pTransform->GlobalTranslate((toNewAxes(offset) - offset).Cast<float_t>());
            pTransform->SetGlobalRotation(MakeRotation(forward, up));
        }
    }

    Transform* CelestialSystem::GetFreeObjectTransform(SceneObject* pObject) const {
        if (!pObject || pObject->IsDestroyed()) {
            return nullptr;
        }

        auto&& pGameObject = dynamic_cast<GameObject*>(pObject);
        if (!pGameObject || IsCelestialObject(pGameObject)) {
            return nullptr;
        }

        /// Только 3D: у UI (TransformRect, Transform2D) свои координаты экрана
        auto&& pTransform = pGameObject->TryGetTransform();
        if (!pTransform || pTransform->GetMeasurement() != Measurement::Space3D) {
            return nullptr;
        }

        return const_cast<Transform*>(pTransform.Get());
    }

    void CelestialSystem::SyncSurfaces() const {
        auto&& pReference = GetReferenceBody();

        for (auto&& pComponent : m_pRegisteredScene->GetActiveComponents<CelestialBody>()) {
            auto&& pBody = static_cast<CelestialBody*>(pComponent);
            auto&& pSurface = pBody->GetSurfaceObject();
            if (!pSurface) {
                continue;
            }

            const bool isEnabled = pBody == pReference;
            if (pSurface->IsEnabled() != isEnabled) {
                pSurface->SetEnabled(isEnabled);
            }
        }
    }

    CelestialBody* CelestialSystem::FindDominantBody(const SR_MATH_NS::Vector3<double_t>& point, double_t time) const {
        auto&& pReference = GetReferenceBody();
        const double_t hysteresis = SR_CLAMP(static_cast<double_t>(m_referenceHysteresis), 0.0, 0.5);

        CelestialBody* pDominant = nullptr;
        double_t dominantSphere = 0.0;

        for (auto&& pComponent : m_pRegisteredScene->GetActiveComponents<CelestialBody>()) {
            auto&& pBody = static_cast<CelestialBody*>(pComponent);

            const double_t sphere = pBody->GetSphereOfInfluence();
            if (sphere <= 0.0) {
                continue;
            }

            /// Войти в сферу - глубже границы, выйти из текущей - дальше нее: без этого на границе смена каждый кадр
            const double_t factor = pBody == pReference ? 1.0 + hysteresis : 1.0 - hysteresis;
            if ((pBody->GetAbsolutePosition(time) - point).Length() >= sphere * factor) {
                continue;
            }

            if (!pDominant || sphere < dominantSphere) {
                pDominant = pBody;
                dominantSphere = sphere;
            }
        }

        return pDominant;
    }

    bool CelestialSystem::IsCelestialObject(const GameObject* pRootObject) const {
        /// По родителям, а не GetRoot(): у детей, загруженных из префаба, корень может быть ещё не выставлен
        auto&& isInHierarchy = [pRootObject](const SceneObject* pObject) {
            while (pObject && pObject->GetParent()) {
                pObject = pObject->GetParent().Get();
            }
            return pObject && pObject == pRootObject;
        };

        for (auto&& pComponent : m_pRegisteredScene->GetActiveComponents<CelestialBody>()) {
            auto&& pBody = static_cast<CelestialBody*>(pComponent);
            if (isInHierarchy(pBody->GetGameObject().Get()) || isInHierarchy(pBody->GetSurfaceObject())) {
                return true;
            }
        }

        /// Система (и FloatingOrigin рядом с ней) задает систему отсчета, а не находится в ней
        return isInHierarchy(GetGameObject().Get());
    }

    void CelestialSystem::OrientToObserver(CelestialBody* pBody, const SR_MATH_NS::FVector3& directionToBody) const {
        auto&& pObject = pBody->GetOrientedObject();
        auto&& pTransform = pObject ? pObject->GetTransform() : nullptr;
        if (!pTransform) {
            return;
        }

        const SR_MATH_NS::FVector3 forward = -directionToBody;

        /// Порог: каждый поворот света пересчитывает освещение и сдвигает тени - не чаще, чем заметно глазу
        const float_t cosThreshold = std::cos(SR_RAD(SR_MAX(m_orientThreshold, 0.f)));
        if (SR_MATH_NS::FVector3::Dot(pTransform->Forward(), forward) > cosThreshold) {
            return;
        }

        pTransform->SetGlobalRotation(MakeRotation(forward, SR_MATH_NS::FVector3::Up()));
    }

    SR_MATH_NS::Vector3<double_t> CelestialSystem::SceneToInertial(const CelestialBody* pReference, const SR_MATH_NS::FVector3& point, double_t time) {
        if (!pReference) {
            return point.CastToDouble();
        }

        /// Разность - во float сцены (вблизи тела), большие числа появляются только в double
        const SR_MATH_NS::Vector3<double_t> offset = (point - pReference->GetSceneCenter()).CastToDouble();
        return pReference->GetAbsolutePosition(time) + SceneDirectionToInertial(pReference, offset, time);
    }

    SR_MATH_NS::FVector3 CelestialSystem::InertialToScene(const CelestialBody* pReference, const SR_MATH_NS::Vector3<double_t>& point, double_t time) {
        if (!pReference) {
            return point.Cast<float_t>();
        }

        const SR_MATH_NS::Vector3<double_t> offset = point - pReference->GetAbsolutePosition(time);
        const SR_MATH_NS::Vector3<double_t> sceneOffset = HasRotatingAxes(pReference) ? pReference->InertialToBody(offset, time) : offset;
        return pReference->GetSceneCenter() + sceneOffset.Cast<float_t>();
    }

    SR_MATH_NS::Vector3<double_t> CelestialSystem::SceneDirectionToInertial(const CelestialBody* pReference, const SR_MATH_NS::FVector3& direction, double_t time) {
        return SceneDirectionToInertial(pReference, direction.CastToDouble(), time);
    }

    SR_MATH_NS::Vector3<double_t> CelestialSystem::SceneDirectionToInertial(const CelestialBody* pReference, const SR_MATH_NS::Vector3<double_t>& direction, double_t time) {
        return HasRotatingAxes(pReference) ? pReference->BodyToInertial(direction, time) : direction;
    }

    SR_MATH_NS::FVector3 CelestialSystem::InertialDirectionToScene(const CelestialBody* pReference, const SR_MATH_NS::Vector3<double_t>& direction, double_t time) {
        return (HasRotatingAxes(pReference) ? pReference->InertialToBody(direction, time) : direction).Cast<float_t>();
    }

    SR_MATH_NS::Quaternion CelestialSystem::ConvertRotation(const CelestialBody* pFrom, const CelestialBody* pTo, const SR_MATH_NS::Quaternion& rotation, double_t time) {
        const SR_MATH_NS::FVector3 forward = InertialDirectionToScene(pTo, SceneDirectionToInertial(pFrom, rotation * SR_MATH_NS::FVector3::Forward(), time), time);
        const SR_MATH_NS::FVector3 up = InertialDirectionToScene(pTo, SceneDirectionToInertial(pFrom, rotation * SR_MATH_NS::FVector3::Up(), time), time);
        return MakeRotation(forward, up);
    }

    bool CelestialSystem::HasRotatingAxes(const CelestialBody* pReference) {
        return pReference && pReference->GetSurfaceObject();
    }

    SR_MATH_NS::Quaternion CelestialSystem::MakeRotation(const SR_MATH_NS::FVector3& forward, const SR_MATH_NS::FVector3& upHint) {
        const SR_MATH_NS::FVector3 forwardNormalized = forward.Normalize();

        SR_MATH_NS::FVector3 up = upHint;
        if (std::abs(SR_MATH_NS::FVector3::Dot(up.Normalize(), forwardNormalized)) > 0.999f) {
            up = std::abs(forwardNormalized.y) < 0.999f ? SR_MATH_NS::FVector3::Up() : SR_MATH_NS::FVector3::Right();
        }

        const SR_MATH_NS::FVector3 right = up.Cross(forwardNormalized).Normalize();
        return SR_MATH_NS::Quaternion::FromBasis(right, forwardNormalized.Cross(right), forwardNormalized);
    }

    CelestialSystem* CelestialSystem::Find(const SR_WORLD_NS::Scene* pScene) {
        return pScene ? pScene->GetActiveComponent<CelestialSystem>() : nullptr;
    }

    SR_MATH_NS::FVector4 CelestialSystem::FindSkyRotation(const SR_WORLD_NS::Scene* pScene) {
        if (auto&& pSystem = Find(pScene)) {
            return pSystem->GetSkyRotation();
        }
        return SR_MATH_NS::FVector4(0.f, 0.f, 0.f, 0.f);
    }
}
