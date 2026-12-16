//
// Created by Monika on 16.12.2026.
//

#ifndef SR_ENGINE_UTILS_WORLD_WIND_H
#define SR_ENGINE_UTILS_WORLD_WIND_H

#include <Utils/ECS/Component.h>
#include <Utils/Math/Vector3.h>

namespace SR_WORLD_NS {
    class Scene;
}

namespace SR_UTILS_NS {
    /// Ветер сцены на текущий кадр. Те же формулы для шейдеров - Common/wind.srsl: поле порывов обязано совпадать.
    /// position во всех методах - процедурная координата (worldProceduralPosition): на сфере от центра, в плоском мире абсолютная
    struct SR_COMMON_DLL_API WindState {
        /// Скорость (м/с), при которой сила ветра равна 1
        static constexpr float_t REFERENCE_SPEED = 5.f;
        /// Период шума порывов в ячейках
        static constexpr float_t NOISE_PERIOD = 289.f;
        /// Период часов (2 * pi * 1000): колебания с частотой, кратной 0.001, не рвутся при их сбросе
        static constexpr double_t CLOCK_PERIOD = 6283.185307179586;

        /// Единичное, в мировых осях. Вдоль поверхности его проецирует потребитель
        SR_MATH_NS::FVector3 direction = SR_MATH_NS::FVector3(1.f, 0.f, 0.f);
        /// Средняя скорость, м/с
        float_t speed = 0.f;
        /// 0 - ветер ровный, 1 - в порывах в полтора раза сильнее среднего, между ними слабее вдвое
        float_t gustStrength = 1.f;
        /// Размер порыва, м
        float_t gustSize = 33.f;
        /// На сколько метров ветер снёс воздух: интеграл скорости. Узоры, плывущие по ветру, сдвигаются на него, а не на
        /// время * скорость - иначе прыгают при каждой смене ветра
        SR_MATH_NS::FVector3 travel;
        /// Снос поля порывов в ячейках, в пределах NOISE_PERIOD
        SR_MATH_NS::FVector3 gustOffset;
        /// Часы колебаний, секунды в пределах CLOCK_PERIOD
        float_t clock = 0.f;

        /// Насколько сильно ветер гнёт предметы: 0 - штиль, 1 - при REFERENCE_SPEED, дальше растёт медленнее скорости
        SR_NODISCARD float_t GetForce() const noexcept;
        /// 0 - затишье, 1 - порыв
        SR_NODISCARD float_t GetGust(const SR_MATH_NS::FVector3& position) const noexcept;
        /// Скорость ветра в точке с верхом up, вдоль поверхности
        SR_NODISCARD SR_MATH_NS::FVector3 GetVelocity(const SR_MATH_NS::FVector3& position, const SR_MATH_NS::FVector3& up) const noexcept;

        /// Снос воздуха и время с начала отсчёта. После смены gustSize вызвать снова: от него зависит gustOffset
        void SetTravel(const SR_MATH_NS::Vector3<double_t>& distance, double_t seconds) noexcept;
    };

    /// Ветер мира: один на сцену. От него качаются трава и объекты с HAS_WIND, плывут облака и туман, сносит частицы,
    /// идут волны. Погода игры меняет направление и скорость, системы читают ветер через FindState и GetVelocityAt.
    /// Без компонента дует слабый ветер по умолчанию.
    /// @category(World)
    class SR_COMMON_DLL_API WorldWind final : public Component {
        SR_CLASS()
        using Super = Component;
    public:
        WorldWind();

    public:
        void OnEnable() override;
        void OnDisable() override;
        void OnDestroy() override;
        void Update(float_t dt) override;

        SR_NODISCARD bool ExecuteInEditMode() const override { return true; }

        SR_NODISCARD const WindState& GetState() const noexcept { return m_state; }

        /// Длина вектора не важна
        /// @method
        void SetDirection(const SR_MATH_NS::FVector3& direction) { m_direction = direction; }
        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FVector3 GetDirection() const noexcept { return m_direction; }
        /// @method
        void SetSpeed(float_t speed) { m_speed = SR_MAX(speed, 0.f); }
        /// @method @evaluate
        SR_NODISCARD float_t GetSpeed() const noexcept { return m_speed; }

        /// Скорость ветра с порывами в точке мира, м/с, вдоль поверхности
        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FVector3 GetVelocityAt(const SR_MATH_NS::FVector3& position) const;

        /// nullptr - в сцене нет ветра
        SR_NODISCARD static const WorldWind* Find(const SR_WORLD_NS::Scene* pScene);
        /// Ветер сцены, без компонента - ветер по умолчанию
        SR_NODISCARD static WindState FindState(const SR_WORLD_NS::Scene* pScene);
        /// Скорость ветра с порывами в точке мира, вдоль поверхности формы мира сцены
        SR_NODISCARD static SR_MATH_NS::FVector3 FindVelocity(const SR_WORLD_NS::Scene* pScene, const WindState& state, const SR_MATH_NS::FVector3& position);

    private:
        void RegisterWind();
        void UnregisterWind();

    private:
        SR_WORLD_NS::Scene* m_pRegisteredScene = nullptr;

        WindState m_state;
        /// Сглаженная скорость, м/с
        SR_MATH_NS::FVector3 m_velocity;
        SR_MATH_NS::Vector3<double_t> m_travel;
        double_t m_clock = 0.0;
        bool m_hasVelocity = false;

        /// @property @getter(GetDirection) @setter(SetDirection) @tooltip(World direction the air moves to. The length does not matter)
        SR_MATH_NS::FVector3 m_direction = SR_MATH_NS::FVector3(1.f, 0.f, 0.35f);
        /// @property @getter(GetSpeed) @setter(SetSpeed) @drag(0.1f) @range(0.f, 100.f) @tooltip(Mean speed, meters per second)
        float_t m_speed = 5.f;
        /// @property @drag(0.01f) @range(0.f, 1.f) @tooltip(0 - steady wind. 1 - strong gusts with lulls between them)
        float_t m_gustStrength = 1.f;
        /// @property @drag(0.1f) @range(1.f, 1000.f) @tooltip(Size of a gust, meters)
        float_t m_gustSize = 33.f;
        /// @property @drag(0.1f) @range(0.f, 60.f) @tooltip(Time for a change of the speed or the direction to take effect, seconds)
        float_t m_transitionTime = 2.f;

    };
}

#endif //SR_ENGINE_UTILS_WORLD_WIND_H
