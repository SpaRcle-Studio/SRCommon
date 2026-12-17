//
// Created by Monika on 29.11.2026.
//

#ifndef SR_ENGINE_UTILS_CELESTIAL_SYSTEM_H
#define SR_ENGINE_UTILS_CELESTIAL_SYSTEM_H

#include <Utils/World/CelestialBody.h>
#include <Utils/Math/Quaternion.h>

namespace SR_UTILS_NS {
    /// Время вселенной и система отсчета для небесных тел (CelestialBody) сцены.
    /// Время вселенной = эпоха сцены (universeTime) + игровое время (GameClock): скорость и пауза - у часов.
    /// Сцена живет в осях опорного тела: оно неподвижно, его центр - CelestialBody::GetSceneCenter, оси - оси сцены.
    /// Суточное вращение и орбита опорного тела переносятся на остальные тела (направления на них) и на небо
    /// (GetSkyRotation - поворот осей сцены в инерциальные, для звезд). Без опорного тела оси сцены - инерциальные.
    /// Опорным может становиться тело, в сфере влияния которого наблюдатель (autoReference): свободные корневые объекты
    /// (не тела и не их поверхности) переносятся в оси нового тела, поверхность включена только у опорного.
    /// Поэтому всё, что стоит на теле (постройки), должно быть в иерархии его объекта поверхности.
    /// Наблюдателя каждый кадр передает движок после физики и LateUpdate (EngineScene). Один на сцену.
    /// @category(World)
    class SR_COMMON_DLL_API CelestialSystem final : public Component {
        SR_CLASS()
        using Super = Component;
    public:
        CelestialSystem();

    public:
        void OnEnable() override;
        void OnDisable() override;
        void OnDestroy() override;

        /// Считает тела и в редакторе: положение светил видно и меняется правкой universeTime
        SR_NODISCARD bool ExecuteInEditMode() const override { return true; }

        /// isRunning - сцена симулируется (игровое время идет, опорное тело может смениться). Вне симуляции
        /// игровое время стоит, а simulateInEditMode двигает эпоху сцены
        void Update(const SR_MATH_NS::FVector3& observerPosition, float_t dt, bool isRunning);

        /// @method @evaluate
        SR_NODISCARD double_t GetUniverseTime() const noexcept;
        /// Время вселенной в момент игрового времени gameTime (GameClock)
        /// @method @evaluate
        SR_NODISCARD double_t GetUniverseTimeAt(double_t gameTime) const noexcept { return m_universeTime + gameTime; }
        /// Сдвигает эпоху сцены так, чтобы текущее время вселенной стало time
        /// @method
        void SetUniverseTime(double_t time) noexcept;

        SR_NODISCARD CelestialBody* GetReferenceBody() const noexcept { return m_referenceBody.GetRaw(); }

        /// Сделать тело опорным сейчас: свободные корневые объекты переносятся в его оси, поверхности переключаются
        void SwitchReference(CelestialBody* pBody);
        /// То же по имени объекта тела. false - тела с таким именем нет
        /// @method
        bool SwitchReferenceByName(StringAtom bodyName);
        /// Начальное опорное тело сцены, чьи тела созданы в рантайме: положения объектов сцены уже заданы в его осях
        /// и не переносятся
        /// @method
        void SetReferenceBody(const SR_HTYPES_NS::Ref<CelestialBody>& pBody);

        /// Центр опорного тела в сцене (CelestialBody::GetSceneCenter), без опорного - ноль
        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FVector3 GetReferenceCenter() const;
        /// Радиус опорного тела, без опорного - 0
        /// @method @evaluate
        SR_NODISCARD double_t GetReferenceRadius() const;
        /// Направление от опорного тела на звезду системы в осях сцены (дневная сторона), без звезды - ноль
        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FVector3 GetReferenceStarDirection() const noexcept { return m_referenceStarDirection; }

        /// Поворот осей сцены в инерциальные, кватернион (x, y, z, w)
        SR_NODISCARD const SR_MATH_NS::FVector4& GetSkyRotation() const noexcept { return m_skyRotation; }

        /// Тело по имени его объекта, nullptr - такого нет
        SR_NODISCARD CelestialBody* FindBody(StringAtom bodyName) const;
        /// То же для скриптов
        /// @method
        SR_NODISCARD SR_HTYPES_NS::Ref<CelestialBody> FindBodyByName(StringAtom bodyName) const;

        /// Точка сцены в системе отсчета тела: смещение от центра тела в его осях (в тех, что были бы у сцены, будь тело
        /// опорным). Не зависит от плавающего начала и опорного тела сцены, поэтому так точки передаются между сценами.
        /// Для другого тела, кроме опорного, - через инерциальную систему на текущее время вселенной
        SR_NODISCARD SR_MATH_NS::Vector3<double_t> SceneToBody(const CelestialBody* pBody, const SR_MATH_NS::FVector3& point) const;
        SR_NODISCARD SR_MATH_NS::FVector3 BodyToScene(const CelestialBody* pBody, const SR_MATH_NS::Vector3<double_t>& point) const;
        /// Поворот из осей сцены в оси тела и обратно
        SR_NODISCARD SR_MATH_NS::Quaternion SceneToBodyRotation(const CelestialBody* pBody, const SR_MATH_NS::Quaternion& rotation) const;
        SR_NODISCARD SR_MATH_NS::Quaternion BodyToSceneRotation(const CelestialBody* pBody, const SR_MATH_NS::Quaternion& rotation) const;

        /// Активная система сцены, nullptr - небесных тел нет
        SR_NODISCARD static CelestialSystem* Find(const SR_WORLD_NS::Scene* pScene);
        /// Поворот неба сцены (без системы - нулевой кватернион: шейдер считает его отсутствием поворота)
        SR_NODISCARD static SR_MATH_NS::FVector4 FindSkyRotation(const SR_WORLD_NS::Scene* pScene);

    private:
        void RegisterSystem();
        void UnregisterSystem();

        void SwitchReference(CelestialBody* pBody, double_t time);
        /// Свободные объекты выше corotationAltitude не вращаются вместе с опорным телом (оси сцены вращаются с ним)
        void KeepFreeObjectsInertial(double_t previousTime, double_t time) const;
        /// Трансформ свободного корневого 3D-объекта (не тело, не поверхность, не система), nullptr - не свободный
        SR_NODISCARD Transform* GetFreeObjectTransform(SceneObject* pObject) const;
        /// Поверхность включена только у опорного тела
        void SyncSurfaces() const;
        /// Тело с самой малой сферой влияния, содержащей точку (с гистерезисом у текущего опорного)
        SR_NODISCARD CelestialBody* FindDominantBody(const SR_MATH_NS::Vector3<double_t>& point, double_t time) const;
        /// Корневой объект, в иерархии которого тело или поверхность тела, - при смене опорного тела не переносится
        SR_NODISCARD bool IsCelestialObject(const GameObject* pRootObject) const;

        void OrientToObserver(CelestialBody* pBody, const SR_MATH_NS::FVector3& directionToBody) const;

        /// Точка/направление сцены (в осях опорного тела pReference) <-> инерциальная система
        SR_NODISCARD static SR_MATH_NS::Vector3<double_t> SceneToInertial(const CelestialBody* pReference, const SR_MATH_NS::FVector3& point, double_t time);
        SR_NODISCARD static SR_MATH_NS::FVector3 InertialToScene(const CelestialBody* pReference, const SR_MATH_NS::Vector3<double_t>& point, double_t time);
        SR_NODISCARD static SR_MATH_NS::Vector3<double_t> SceneDirectionToInertial(const CelestialBody* pReference, const SR_MATH_NS::FVector3& direction, double_t time);
        SR_NODISCARD static SR_MATH_NS::Vector3<double_t> SceneDirectionToInertial(const CelestialBody* pReference, const SR_MATH_NS::Vector3<double_t>& direction, double_t time);
        /// Оси сцены вращаются с опорным телом, только если на нём есть поверхность: у тела без неё (звезда)
        /// стоять не на чем, а вращение осей уводило бы свободные объекты по кругу. Иначе оси сцены - инерциальные
        SR_NODISCARD static bool HasRotatingAxes(const CelestialBody* pReference);
        SR_NODISCARD static SR_MATH_NS::FVector3 InertialDirectionToScene(const CelestialBody* pReference, const SR_MATH_NS::Vector3<double_t>& direction, double_t time);
        /// Поворот из осей сцены с опорным pFrom в оси сцены с опорным pTo
        SR_NODISCARD static SR_MATH_NS::Quaternion ConvertRotation(const CelestialBody* pFrom, const CelestialBody* pTo, const SR_MATH_NS::Quaternion& rotation, double_t time);
        /// Поворот, при котором Forward объекта = forward, а верх близок к upHint
        SR_NODISCARD static SR_MATH_NS::Quaternion MakeRotation(const SR_MATH_NS::FVector3& forward, const SR_MATH_NS::FVector3& upHint);

    private:
        SR_WORLD_NS::Scene* m_pRegisteredScene = nullptr;

        /// @property @tooltip(Body the scene is attached to: it does not move or rotate, everything else moves around it)
        EntityRef<CelestialBody> m_referenceBody;
        /// @property @tooltip(Universe time at the game time 0, seconds. Positions of all bodies are defined by the universe time = this + game time)
        double_t m_universeTime = 0.0;
        /// @property @tooltip(Universe seconds per real second when simulating outside of the play mode)
        float_t m_editTimeScale = 1.f;
        /// @property @tooltip(Advance the universe time outside of the play mode too (editor))
        bool m_simulateInEditMode = false;
        /// @property @tooltip(Oriented objects (lights) are rotated only when the direction changes by more than this angle, degrees)
        float_t m_orientThreshold = 0.02f;
        /// @property @tooltip(In play mode the reference body becomes the body whose sphere of influence contains the observer)
        bool m_autoReference = false;
        /// @property @tooltip(Sphere of influence margin against switching back and forth on its border, fraction of the radius)
        float_t m_referenceHysteresis = 0.05f;
        /// @property @tooltip(Free objects below this altitude (in radii of the reference body) rotate with it, twice higher they keep their inertial position and orientation)
        float_t m_corotationAltitude = 0.25f;

        SR_MATH_NS::FVector4 m_skyRotation = SR_MATH_NS::FVector4(0.f, 0.f, 0.f, 1.f);
        SR_MATH_NS::FVector3 m_referenceStarDirection;
        /// Время прошлого Update: игровые часы двигаются до него, шаг виден только по разнице
        double_t m_lastUniverseTime = 0.0;
        bool m_hasLastUniverseTime = false;

    };
}

#endif //SR_ENGINE_UTILS_CELESTIAL_SYSTEM_H
