//
// Created by Monika on 29.11.2026.
//

#ifndef SR_ENGINE_UTILS_CELESTIAL_BODY_H
#define SR_ENGINE_UTILS_CELESTIAL_BODY_H

#include <Utils/ECS/Component.h>
#include <Utils/ECS/EntityRef.h>
#include <Utils/Math/Vector4.h>

namespace SR_WORLD_NS {
    class Scene;
}

namespace SR_UTILS_NS {
    /// Небесное тело "на рельсах": положение - функция времени по элементам Кеплера вокруг родителя, без интегрирования.
    /// Инерциальная система: плоскость эклиптики XZ, север +Y, единицы - метры и секунды, всё в double.
    /// Оси тела (body-fixed): полюс - локальная +Y, суточное вращение вокруг неё. Тело без родителя - корень системы
    /// (звезда), стоит в начале инерциальной системы. Считает тела CelestialSystem сцены.
    /// @category(World)
    class SR_COMMON_DLL_API CelestialBody final : public Component {
        SR_CLASS()
        using Super = Component;
    public:
        CelestialBody();

    public:
        void OnEnable() override;
        void OnDisable() override;
        void OnDestroy() override;

        SR_NODISCARD bool ExecuteInEditMode() const override { return true; }

        SR_NODISCARD CelestialBody* GetParentBody() const noexcept;
        /// Тело, вокруг которого обращается это; пустая ссылка - корень системы
        /// @method
        void SetParentBody(const SR_HTYPES_NS::Ref<CelestialBody>& pParent);
        /// Корень цепочки родителей (звезда системы), для корня - он сам
        SR_NODISCARD const CelestialBody* GetRootBody() const noexcept;

        /// Положение в инерциальной системе на момент time
        SR_NODISCARD SR_MATH_NS::Vector3<double_t> GetAbsolutePosition(double_t time) const;
        /// Положение относительно родителя на момент time (без родителя - ноль)
        SR_NODISCARD SR_MATH_NS::Vector3<double_t> GetOrbitPosition(double_t time) const;

        /// Вектор из осей тела в инерциальные оси и обратно (повороты, без переноса)
        SR_NODISCARD SR_MATH_NS::Vector3<double_t> BodyToInertial(const SR_MATH_NS::Vector3<double_t>& vector, double_t time) const;
        SR_NODISCARD SR_MATH_NS::Vector3<double_t> InertialToBody(const SR_MATH_NS::Vector3<double_t>& vector, double_t time) const;
        /// Поворот осей тела в инерциальные - кватернион (x, y, z, w)
        SR_NODISCARD SR_MATH_NS::FVector4 GetBodyToInertialQuaternion(double_t time) const;

        /// Сфера влияния (Лаплас): r = a * (mu / mu_родителя)^(2/5). Внутри неё тело - главное для наблюдателя.
        /// У тела без родителя - бесконечность
        /// @method @evaluate
        SR_NODISCARD double_t GetSphereOfInfluence() const;

        /// Объект поверхности (Terrain, WorldShape, GravityField): включён, только пока тело опорное
        SR_NODISCARD GameObject* GetSurfaceObject() const noexcept;
        /// Центр тела в сцене: позиция объекта поверхности, без него - позиция объекта тела
        SR_NODISCARD SR_MATH_NS::FVector3 GetSceneCenter() const;

        /// Период обращения вокруг родителя (закон Кеплера), 0 - не обращается
        /// @method @evaluate
        SR_NODISCARD double_t GetOrbitalPeriod() const;
        /// Звездный период вращения, 0 - не вращается
        /// @method @evaluate
        SR_NODISCARD double_t GetRotationPeriod() const noexcept { return m_rotationPeriod; }
        /// Период смены сезонов: обращение вокруг звезды относительно оси, которая сама поворачивается (precessionPeriod).
        /// У спутника - год его планеты, 0 - сезоны не меняются
        /// @method @evaluate
        SR_NODISCARD double_t GetSeasonPeriod() const;
        /// Средние солнечные сутки, 0 - звезда не восходит и не заходит
        /// @method @evaluate
        SR_NODISCARD double_t GetSolarDay() const;
        /// Направление от тела на звезду системы в осях тела (полюс +Y) на момент time, у звезды - ноль.
        /// Широта направления - склонение звезды (сезоны), долгота - местное время суток
        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FVector3 GetBodyStarDirectionAt(double_t time) const;

        /// @method @evaluate
        SR_NODISCARD double_t GetGravitationalParameter() const noexcept { return m_gravitationalParameter; }
        /// @method @evaluate
        SR_NODISCARD double_t GetRadius() const noexcept { return m_radius; }
        /// @method @evaluate
        SR_NODISCARD double_t GetSemiMajorAxis() const noexcept { return m_semiMajorAxis; }
        SR_NODISCARD bool IsOrientToObserver() const noexcept { return m_orientToObserver; }
        /// Объект, который разворачивается к наблюдателю (orientToObserver): заданный или объект тела
        SR_NODISCARD GameObject* GetOrientedObject() const noexcept;
        SR_NODISCARD bool IsDrawInSky() const noexcept { return m_drawInSky; }
        SR_NODISCARD const SR_MATH_NS::FColor& GetSkyColor() const noexcept { return m_skyColor; }
        SR_NODISCARD float_t GetSkyBrightness() const noexcept { return m_skyBrightness; }
        SR_NODISCARD float_t GetSkyBands() const noexcept { return m_skyBands; }

        SR_NODISCARD float_t GetAtmosphereDensity() const noexcept { return m_atmosphereDensity; }
        SR_NODISCARD float_t GetAtmosphereHeight() const noexcept { return m_atmosphereHeight; }
        SR_NODISCARD const SR_MATH_NS::FColor& GetAtmosphereColor() const noexcept { return m_atmosphereColor; }
        SR_NODISCARD float_t GetAtmosphereHaze() const noexcept { return m_atmosphereHaze; }

        /// Направление от наблюдателя на тело в осях сцены и расстояние - на момент последнего CelestialSystem::Update
        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FVector3 GetObserverDirection() const noexcept { return m_observerDirection; }
        /// @method @evaluate
        SR_NODISCARD double_t GetObserverDistance() const noexcept { return m_observerDistance; }
        /// Угловой радиус тела с позиции наблюдателя, радианы
        /// @method @evaluate
        SR_NODISCARD float_t GetAngularRadius() const noexcept;
        /// Направление от тела на звезду системы в осях сцены (освещенная сторона), у звезды - ноль
        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FVector3 GetStarDirection() const noexcept { return m_starDirection; }

        void SetObserverState(const SR_MATH_NS::FVector3& direction, double_t distance, const SR_MATH_NS::FVector3& starDirection) noexcept;

    private:
        void RegisterBody();
        void UnregisterBody();

        SR_NODISCARD SR_MATH_NS::Vector3<double_t> GetAbsolutePosition(double_t time, uint32_t depth) const;
        /// Поворот вокруг полюса, отсчитанный от направления наклона оси
        SR_NODISCARD double_t GetRotationAngle(double_t time) const;
        /// Поворот направления наклона оси вокруг севера эклиптики
        SR_NODISCARD double_t GetPrecessionAngle(double_t time) const;
        /// Период обращения вокруг звезды: у спутника - период планеты
        SR_NODISCARD double_t GetStarOrbitPeriod() const;

        /// Угол поворота с периодом period (со знаком) на момент time, 0 - поворота нет
        SR_NODISCARD static double_t GetPeriodicAngle(double_t time, double_t period);
        /// Частота оборотов, 0 - поворота нет
        SR_NODISCARD static double_t GetFrequency(double_t period);

        SR_NODISCARD static SR_MATH_NS::Vector3<double_t> RotateX(const SR_MATH_NS::Vector3<double_t>& vector, double_t angle);
        SR_NODISCARD static SR_MATH_NS::Vector3<double_t> RotateY(const SR_MATH_NS::Vector3<double_t>& vector, double_t angle);
        SR_NODISCARD static double_t SolveEccentricAnomaly(double_t meanAnomaly, double_t eccentricity);

    private:
        SR_WORLD_NS::Scene* m_pRegisteredScene = nullptr;

        /// @property @tooltip(Body this one orbits. Empty - root of the system (star) at the origin)
        EntityRef<CelestialBody> m_parent;
        /// @property @tooltip(Surface object (Terrain, WorldShape, GravityField). Enabled only while the body is the reference one, its position is the body center in the scene)
        EntityRef<GameObject> m_surface;

        /// @property @group(Body) @tooltip(Gravitational parameter GM, m^3/s^2. Surface gravity g = GM / R^2)
        double_t m_gravitationalParameter = 3.924e9;
        /// @property @group(Body) @tooltip(Mean radius, meters)
        double_t m_radius = 20000.0;

        /// @property @group(Orbit) @tooltip(Semi-major axis, meters)
        double_t m_semiMajorAxis = 0.0;
        /// @property @group(Orbit) @tooltip(0 - circle, < 1 - ellipse)
        double_t m_eccentricity = 0.0;
        /// @property @group(Orbit) @tooltip(Inclination to the ecliptic (XZ plane), degrees)
        double_t m_inclination = 0.0;
        /// @property @group(Orbit) @tooltip(Longitude of the ascending node, degrees)
        double_t m_ascendingNode = 0.0;
        /// @property @group(Orbit) @tooltip(Argument of periapsis, degrees)
        double_t m_periapsisArgument = 0.0;
        /// @property @group(Orbit) @tooltip(Mean anomaly at universe time 0, degrees)
        double_t m_meanAnomaly = 0.0;

        /// @property @group(Rotation) @tooltip(Sidereal rotation period around the local +Y axis, seconds. 0 - no rotation)
        double_t m_rotationPeriod = 0.0;
        /// @property @group(Rotation) @tooltip(Rotation angle at universe time 0, degrees)
        double_t m_rotationPhase = 0.0;
        /// @property @group(Rotation) @tooltip(Tilt of the rotation axis from the ecliptic north (around X), degrees)
        double_t m_axialTilt = 0.0;
        /// @property @group(Rotation) @tooltip(Period of the axis turn around the ecliptic north, seconds. Negative - against the orbital motion, seasons change faster than the orbit. The day length and the orbit stay the same. 0 - the axis does not turn)
        double_t m_precessionPeriod = 0.0;

        /// @property @tooltip(Rotate the object so that its forward points from the body to the observer: a DirectionalLight on it shines from the body)
        bool m_orientToObserver = false;
        /// @property @tooltip(Object rotated by orientToObserver instead of the body object, e.g. a child with the light: the body object and its surface child stay still)
        EntityRef<GameObject> m_orientedObject;

        /// @property @group(Sky) @tooltip(Draw the body on the sky when it is far (disk or point). Off - the body is drawn by something else, e.g. a DirectionalLight disk)
        bool m_drawInSky = true;
        /// @property @group(Sky) @tooltip(Surface color seen from afar, includes albedo)
        SR_MATH_NS::FColor m_skyColor = SR_MATH_NS::FColor(0.6f, 0.6f, 0.6f);
        /// @property @group(Sky) @tooltip(Brightness multiplier on the sky)
        float_t m_skyBrightness = 1.f;
        /// @property @group(Sky) @tooltip(Latitude bands seen from afar: 0 - spotty surface, 1 - strong bands)
        float_t m_skyBands = 0.f;

        /// @property @group(Atmosphere) @tooltip(Air density at the surface relative to the Earth-like sky model: 0 - no atmosphere (black sky with stars), 1 - Earth)
        float_t m_atmosphereDensity = 0.f;
        /// @property @group(Atmosphere) @tooltip(Scale height of the air, meters: density falls e times per this height. Above a few heights the sky turns into space)
        float_t m_atmosphereHeight = 8000.f;
        /// @property @group(Atmosphere) @tooltip(Rayleigh scattering per channel relative to the Earth air: (1, 1, 1) - blue sky, more red - reddish sky and bluish sunsets)
        SR_MATH_NS::FColor m_atmosphereColor = SR_MATH_NS::FColor(1.f, 1.f, 1.f);
        /// @property @group(Atmosphere) @tooltip(Haze (Mie scattering: dust, aerosols) relative to the Earth air)
        float_t m_atmosphereHaze = 1.f;

        SR_MATH_NS::FVector3 m_observerDirection;
        SR_MATH_NS::FVector3 m_starDirection;
        double_t m_observerDistance = 0.0;

    };
}

#endif //SR_ENGINE_UTILS_CELESTIAL_BODY_H
