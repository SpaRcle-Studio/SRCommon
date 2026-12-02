//
// Created by Nikita on 30.12.2020.
//

#ifndef SR_ENGINE_TIME_H
#define SR_ENGINE_TIME_H

#include <Utils/TypeTraits/SRClass.h>
#include <Utils/Common/Singleton.h>

namespace SR_HTYPES_NS {
    /// @noCopyable @noMovable
    class SR_COMMON_DLL_API Time : public Singleton<Time>, public SRClass {
        SR_REGISTER_SINGLETON(Time)
        SR_CLASS()
    public:
        using ClockT = std::chrono::high_resolution_clock;

    public:
        void Update();

        void SetDeltaTime(float_t dt) { m_deltaTime = dt; }
        void SetRawDeltaTime(float_t dt) { m_rawDeltaTime = dt; }
        void SetFixedDeltaTime(float_t dt) { m_fixedDeltaTime = dt; }
        void SetFixedAlpha(float_t alpha) { m_fixedAlpha = alpha; }
        void AdvanceFixedTick() noexcept { ++m_fixedTick; }
        void ResetFixedTick() noexcept { m_fixedTick = 0; }

        /// Номер фиксированного шага симуляции с её запуска. Растет только пока симуляция идет (не на паузе)
        /// @method @evaluate
        SR_NODISCARD uint64_t FixedTick() const noexcept { return m_fixedTick; }
        /// @method @evaluate
        SR_NODISCARD float_t FixedDeltaTime() const noexcept { return m_fixedDeltaTime; }
        /// Доля времени от последнего фиксированного шага до следующего (0..1), для интерполяции физики между шагами
        /// @method @evaluate
        SR_NODISCARD float_t FixedAlpha() const noexcept { return m_fixedAlpha; }
        /// @method @evaluate
        SR_NODISCARD float_t DeltaTime() const noexcept { return m_deltaTime; }
        /// Реальное время кадра без ограничения сверху, в отличие от DeltaTime
        SR_NODISCARD float_t RawDeltaTime() const noexcept { return m_rawDeltaTime; }
        /// @method @evaluate
        SR_NODISCARD uint64_t Count() const noexcept { return m_timeInfo.load().m_point.time_since_epoch().count(); }

        SR_NODISCARD TimePointType Now() const noexcept { return m_timeInfo.load().m_point; }
        SR_NODISCARD float_t FClock() const noexcept { return static_cast<float_t>(Count()) / SR_CLOCKS_PER_SEC / SR_CLOCKS_PER_SEC; }

#if defined(SR_WIN32)
        SR_NODISCARD uint64_t Clock() const noexcept { return static_cast<uint64_t>(m_timeInfo.load().m_clock); }
#else
        SR_NODISCARD uint64_t Clock() const noexcept { return static_cast<uint64_t>(m_timeInfo.load().m_clock) / SR_CLOCKS_PER_SEC; }
#endif

    private:
        float_t m_deltaTime = 0.f;
        float_t m_rawDeltaTime = 0.f;
        float_t m_fixedDeltaTime = 0.f;
        float_t m_fixedAlpha = 1.f;
        uint64_t m_fixedTick = 0;

        struct TimeInfo {
            TimeInfo() = default;

            TimeInfo(TimePointType point, uint64_t clock)
                : m_point(point)
                , m_clock(clock)
            { }

            TimeInfo(const TimeInfo& other) = default;
            TimeInfo& operator=(const TimeInfo& other) = default;

            TimePointType m_point = TimePointType();
            uint64_t m_clock = 0;
        };

        std::atomic<TimeInfo> m_timeInfo = TimeInfo();
    };
}

#endif // SR_ENGINE_TIME_H
