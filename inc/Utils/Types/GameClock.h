//
// Created by Monika on 01.12.2026.
//

#ifndef SR_ENGINE_UTILS_TYPES_GAME_CLOCK_H
#define SR_ENGINE_UTILS_TYPES_GAME_CLOCK_H

#include <Utils/TypeTraits/SRClass.h>
#include <Utils/Common/Singleton.h>

namespace SR_HTYPES_NS {
    /// Игровое время: секунды мира с начала игры, общие для всех сцен. Идет только во время симуляции
    /// (не в редакторе и не на паузе), со своим масштабом. Обнуляется при запуске симуляции, восстанавливать
    /// его из сохранения - дело игры (SetTime). Всё, что должно быть детерминированным во времени мира
    /// (небесные тела, погода, расписания), считается от него, а не накапливается по кадрам.
    /// @noCopyable @noMovable
    class SR_COMMON_DLL_API GameClock : public Singleton<GameClock>, public SRClass {
        SR_REGISTER_SINGLETON(GameClock)
        SR_CLASS()
    public:
        void Advance(float_t dt) noexcept;
        void Reset() noexcept;

        /// @method @evaluate
        SR_NODISCARD double_t GetTime() const noexcept { return m_time; }
        /// Время перескакивает без промежуточных шагов: системы видят один большой шаг
        /// @method
        void SetTime(double_t time) noexcept { m_time = SR_MAX(time, 0.0); }

        /// @method @evaluate
        SR_NODISCARD float_t GetTimeScale() const noexcept { return m_timeScale; }
        /// @method
        void SetTimeScale(float_t timeScale) noexcept { m_timeScale = SR_MAX(timeScale, 0.f); }

        /// @method @evaluate
        SR_NODISCARD bool IsPaused() const noexcept { return m_isPaused; }
        /// Пауза только игрового времени: кадры, физика и скрипты продолжают работать
        /// @method
        void SetPaused(bool paused) noexcept { m_isPaused = paused; }

    private:
        double_t m_time = 0.0;
        float_t m_timeScale = 1.f;
        bool m_isPaused = false;

    };
}

#endif //SR_ENGINE_UTILS_TYPES_GAME_CLOCK_H
