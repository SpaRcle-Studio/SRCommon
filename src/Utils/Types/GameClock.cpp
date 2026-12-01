//
// Created by Monika on 01.12.2026.
//

#include <Utils/Types/GameClock.h>

#include <Codegen/GameClock.generated.hpp>

namespace SR_HTYPES_NS {
    /// Скрипты получают Instance() только у синглтонов, созданных до регистрации биндингов
    SR_MAYBE_UNUSED auto&& gameClockInstance = GameClock::Instance();

    void GameClock::Advance(float_t dt) noexcept {
        if (m_isPaused || dt <= 0.f) {
            return;
        }

        m_time += static_cast<double_t>(dt) * static_cast<double_t>(m_timeScale);
    }

    void GameClock::Reset() noexcept {
        m_time = 0.0;
        m_timeScale = 1.f;
        m_isPaused = false;
    }
}
