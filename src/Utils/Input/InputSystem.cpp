//
// Created by Nikita on 30.12.2020.
//

#include <Utils/Common/Numeric.h>
#include <Utils/Common/StringAtomLiterals.h>
#include <Utils/Common/SubscriptionMessage.h>
#include <Utils/Input/InputSystem.h>
#include <Utils/Input/PointerInput.h>
#include <Utils/Platform/Platform.h>
#include <Utils/Profile/TracyContext.h>
#include <Utils/Types/Thread.h>
#ifdef SR_ANDROID
    #include <Utils/Platform/AndroidInput.h>
#endif

#include <Codegen/InputSystem.generated.hpp>

namespace SR_UTILS_NS {
    std::string_view InputTextEvent::GetText() const { return std::string_view(text, length); }

    uint8_t KeyStateToIndex(Input::State state) {
        switch (state) {
            case Input::State::UnPressed: return 0;
            case Input::State::Down: return 1;
            case Input::State::Pressed: return 2;
            case Input::State::Up: return 3;
            default:
                SRHalt("KeyStateToIndex() : invalid state!");
                return 0;
        }
    }

    void InputTextEvent::SetText(std::string_view newText) {
        if (newText.size() > sizeof(this->text) - 1) {
            SRHalt("InputTextEvent::SetText() : text size exceeds maximum length!");
            return;
        }
        std::memcpy(this->text, newText.data(), newText.size());
        this->text[newText.size()] = '\0'; // null-terminate the string
        length = static_cast<uint8_t>(newText.size());
    }

    void Input::UpdateMouse(float_t /* dt */) {
        SR_TRACY_ZONE;

        auto&& mouseState = SR_PLATFORM_NS::GetMouseState();

        /// Прокрутка приходит и окну без фокуса, если курсор над ним
        m_mouseScroll = (IsSystemInputActive() ? m_mouseScrollCurrent : SR_MATH_NS::FVector2(0, 0)) + m_virtualMouseScroll;
        m_mouseScrollCurrent = SR_MATH_NS::FVector2(0, 0);
        m_virtualMouseScroll = SR_MATH_NS::FVector2(0, 0);

        /// Захват курсора переносит системный курсор: без системного ввода он не захватывается
        auto&& pActiveLock = GetActiveLock();
        const bool isLocked = IsSystemInputActive() && pActiveLock;

        if (isLocked) {
        #ifdef SR_LINUX
            if (SR_PLATFORM_NS::IsCursorLockActive()) {
                /// Wayland path: pointer is locked by compositor, relative deltas are accumulated
                /// via the zwp_relative_pointer_v1 protocol. No warp needed.
                if (!m_isLocked) {
                    m_isLocked = true;
                    SR_PLATFORM_NS::ConsumeAccumulatedMouseDelta(); /// discard stale deltas
                    m_mouseDrag = SR_MATH_NS::FVector2(0, 0);
                } else {
                    m_mouseDrag = SR_PLATFORM_NS::ConsumeAccumulatedMouseDelta();
                }
                /// Cursor visibility is managed by WaylandWindow
            }
        #elif defined(SR_ANDROID)
            const bool newTouch = mouseState.buttonStates[0] &&
                (m_keys[0] == State::UnPressed || m_keys[0] == State::Up);
            m_mousePrev = m_mouse;
            m_mouse = mouseState.position;
            m_mouseDrag = !m_isLocked || newTouch ? SR_MATH_NS::FVector2(0, 0) : m_mouse - m_mousePrev;
            m_isLocked = true;
        #elif defined(SR_EMSCRIPTEN)
            if (SR_PLATFORM_NS::IsCursorLockActive()) {
                if (!m_isLocked) {
                    m_isLocked = true;
                    SR_PLATFORM_NS::ConsumeAccumulatedMouseDelta();
                    m_mouseDrag = SR_MATH_NS::FVector2(0, 0);
                } else {
                    m_mouseDrag = SR_PLATFORM_NS::ConsumeAccumulatedMouseDelta();
                }
            } else {
                SR_PLATFORM_NS::SetCursorLockActive(true);
                /// Pointer lock can only be requested from a user gesture. Keep the old behavior
                /// until the next mouse press activates it.
                if (!m_isLocked) {
                    m_isLocked = true;
                    m_mouse = mouseState.position;
                    m_mouseDrag = SR_MATH_NS::FVector2(0, 0);
                } else {
                    m_mouseDrag = mouseState.position - m_mouse;
                    m_mouse = mouseState.position;
                }
            }
            SetCursorVisible(false);
        #else
            m_mousePrev = pActiveLock->lockRect ? pActiveLock->lockRect->Center() : m_focusedWindowRect->Center();
            m_mousePrev = m_mousePrev.Round();

            if (!m_isLocked) {
                m_mouse = m_mousePrev;
                m_isLocked = true;
            } else {
                m_mouse = mouseState.position;
            }

            SetCursorVisible(false);
            SR_PLATFORM_NS::SetMousePos(m_mousePrev.CastToInt());
            m_mouseDrag = (m_mouse - m_mousePrev);
        #endif
        } else {
            m_mousePrev = m_mouse;
            m_mouse = mouseState.position;
            m_isLocked = false;
        #ifdef SR_EMSCRIPTEN
            SR_PLATFORM_NS::SetCursorLockActive(false);
        #endif
            SetCursorVisible(m_customCursors.empty() || !IsAppFocused());
            /// Позиция системная: без фокуса курсор ходит по чужим окнам, и его сдвиг - не ввод приложения
            m_mouseDrag = IsSystemInputActive() ? (m_mouse - m_mousePrev) : SR_MATH_NS::FVector2(0, 0);
        }

        m_mouseDragPixels = m_mouseDrag;

    #ifdef SR_WIN32
        /// Позиция курсора в физических пикселях: сдвиг приводится к 96 DPI, иначе чувствительность обзора растёт с масштабом экрана.
        /// Системный DPI процесса не меняется до перезахода в систему.
        if (m_mouseDragDPIScale <= 0.f) {
            const double_t dpi = SR_PLATFORM_NS::GetScreenDPI();
            m_mouseDragDPIScale = dpi > 0.0 ? static_cast<float_t>(96.0 / dpi) : 1.f;
        }
        m_mouseDrag = m_mouseDrag * m_mouseDragDPIScale;
    #endif

        m_mouseDrag += m_virtualMouseDrag;
        m_virtualMouseDrag = SR_MATH_NS::FVector2(0, 0);

        for (uint8_t i = 0; i < 5; ++i) {
            if ((IsSystemInputActive() && mouseState.buttonStates[i]) || m_virtualKeys[i] > 0) {
                switch (m_keys[i]) {
                case State::UnPressed:
                    SetState(i, State::Down);
                    break;
                case State::Down:
                    SetState(i, State::Pressed);
                    break;
                case State::Pressed:
                    break; /// skip
                case State::Up:
                    SetState(i, State::Down);
                    break;
                }
            } else {
                switch (m_keys[i]) {
                case State::UnPressed:
                    break; /// skip
                case State::Down:
                case State::Pressed:
                    SetState(i, State::Up);
                    break;
                case State::Up:
                    SetState(i, State::UnPressed);
                    break;
                }
            }
        }
    }

    void Input::UpdateKeyboard() {
        SR_TRACY_ZONE;

        static constexpr State kDownTransition[4] = {
            State::Down,    // UnPressed -> Down
            State::Pressed, // Down -> Pressed
            State::Pressed, // Pressed -> Pressed
            State::Down,    // Up -> Down
        };

        static constexpr State kUpTransition[4] = {
            State::UnPressed, // UnPressed -> UnPressed
            State::Up,        // Down -> Up
            State::Up,        // Pressed -> Up
            State::UnPressed, // Up -> UnPressed
        };

        /// Без фокуса системная клавиатура принадлежит другому окну: зажатые до потери фокуса клавиши отпускаются,
        /// остаются только виртуальные нажатия
        const SR_PLATFORM_NS::KeyboardState keyboardState = IsSystemInputActive() ? SR_PLATFORM_NS::GetSystemKeyboardState() : SR_PLATFORM_NS::KeyboardState();

        for (uint16_t i = 5; i < 256; ++i) {
            const State* table = (keyboardState.keyStates[i] || m_virtualKeys[i] > 0) ? kDownTransition : kUpTransition;
            const State next = table[KeyStateToIndex(m_keys[i])];
            if (next != m_keys[i]) {
                SetState(i, next);
            }
        }
    }

    void Input::Update(float_t dt) {
        SR_TRACY_ZONE;
        SR_LOCK_GUARD;

        if (!m_init) {
            Reset();
            m_init = true;
        }

        ++m_updateIndex;
        m_frameText.clear();

        for (auto&& event : m_textEvents) {
            m_frameText.append(event.GetText());

            SubscriptionMessage msg;
            msg.SetPointer(INPUT_TEXT_EVENT_DATA_ID, &event);
            Broadcast(INPUT_TEXT_EVENT_ID, msg);
        }
        m_textEvents.clear();

    #ifdef SR_ANDROID
        SR_PLATFORM_NS::BeginAndroidInputFrame();
    #endif
        UpdateMouse(dt);
        UpdateKeyboard();
    #if !defined(SR_ANDROID)
        if (IsSystemInputActive()) {
            PointerInput::Instance().CollectMouse();
        }
    #endif
        if (!IsSystemInputActive()) {
            PointerInput::Instance().CancelAll();
        }
        PointerInput::Instance().BeginFrame();
    }

    bool Input::GetKeyDown(KeyCode key) { return !IsKeyCaptured(key) && GetKeyDownRaw(key); }

    bool Input::GetKeyUp(KeyCode key) { return !IsKeyCaptured(key) && SR_MATH_NS::IsMaskIncludedSubMask(m_keys[(int)key], State::Up); }

    bool Input::GetKey(KeyCode key) { return !IsKeyCaptured(key) && GetKeyRaw(key); }

    bool Input::IsKeyCaptured(KeyCode key) const {
        return m_pKeyboardOwner && static_cast<uint8_t>(key) > static_cast<uint8_t>(KeyCode::MouseButton5);
    }

    bool Input::GetKeyDownRaw(KeyCode key) const { return SR_MATH_NS::IsMaskIncludedSubMask(m_keys[(int)key], State::Down); }

    bool Input::GetKeyRaw(KeyCode key) const { return SR_MATH_NS::IsMaskIncludedSubMask(m_keys[(int)key], State::Down) || SR_MATH_NS::IsMaskIncludedSubMask(m_keys[(int)key], State::Pressed); }

    void Input::CaptureKeyboard(const void* pOwner) {
        m_pKeyboardOwner = pOwner;
    }

    void Input::ReleaseKeyboard(const void* pOwner) {
        if (m_pKeyboardOwner == pOwner) {
            m_pKeyboardOwner = nullptr;
        }
    }

    SR_MATH_NS::FVector2 Input::GetMouseDrag() { return m_mouseDrag; }

    bool Input::HasDeviceGravity() const {
    #ifdef SR_ANDROID
        return SR_PLATFORM_NS::HasAndroidDeviceGravity();
    #else
        return false;
    #endif
    }

    SR_MATH_NS::FVector2 Input::GetDeviceGravity() const {
    #ifdef SR_ANDROID
        return SR_PLATFORM_NS::GetAndroidDeviceGravity();
    #else
        return SR_MATH_NS::FVector2(0.f, 0.f);
    #endif
    }

    int32_t Input::GetMouseWheel() const { return m_mouseScroll.CastToInt().y; }

    void Input::SetVirtualKey(KeyCode key, bool isPressed) {
        SR_LOCK_GUARD;

        auto&& pressCount = m_virtualKeys[static_cast<uint8_t>(key)];
        if (isPressed) {
            pressCount = pressCount < SR_UINT8_MAX ? pressCount + 1 : pressCount;
        }
        else if (pressCount > 0) {
            --pressCount;
        }
    }

    void Input::ReleaseVirtualKeys() {
        SR_LOCK_GUARD;
        m_virtualKeys = {};
    }

    void Input::AddVirtualMouseDrag(const SR_MATH_NS::FVector2& drag) {
        SR_LOCK_GUARD;
        m_virtualMouseDrag += drag;
    }

    void Input::AddVirtualMouseScroll(const SR_MATH_NS::FVector2& scroll) {
        SR_LOCK_GUARD;
        m_virtualMouseScroll += scroll;
    }

    bool Input::GetMouseDown(MouseCode code) { return GetKeyDown(static_cast<KeyCode>(code)); }
    bool Input::GetMouseUp(MouseCode code) { return GetKeyUp(static_cast<KeyCode>(code)); }
    bool Input::GetMouse(MouseCode code) { return GetKey(static_cast<KeyCode>(code)); }

    void Input::Reset() {
        for (auto& key : m_keys) {
            key = State::UnPressed;
        }

        ResetMouse();
    }

    void Input::SetState(uint16_t keyIndex, State state) {
        if (m_keys[keyIndex] == state) {
            return;
        }

        m_keys[keyIndex] = state;

        if (state == State::Down && HasSubscriptions()) {
            SubscriptionMessage msg;
            msg.SetInt("KeyCode"_atom, keyIndex);
            Broadcast("Down"_atom, msg);
        } else if (state == State::Up && HasSubscriptions()) {
            SubscriptionMessage msg;
            msg.SetInt("KeyCode"_atom, keyIndex);
            Broadcast("Up"_atom, msg);
        }
    }

    void Input::SetMouseDrag(const SR_MATH_NS::FVector2& drag) {
        m_mouseDrag = drag;
    }

    void Input::SetKeyStates(const KeyStates& states) {
        m_keys = states;
    }

    void Input::ResetMouse() {
        m_mouse = m_mousePrev = SR_PLATFORM_NS::GetMousePos();
        m_mouseScroll = m_mouseScrollCurrent = SR_MATH_NS::FVector2(0.f);
    }

    void Input::Reload() {
        m_init = false;
        Reset();
    }

    void Input::SetCursorVisible(bool isVisible) {
        if (isVisible != m_isVisible) {
            m_isVisible = isVisible;
            SR_PLATFORM_NS::SetCursorVisible(isVisible);
        }
    }

    void Input::SetCustomCursorActive(const void* pOwner, bool active) {
        SR_LOCK_GUARD;
        auto&& pIt = m_customCursors.find(pOwner);
        if (active && pIt == m_customCursors.end()) {
            m_customCursors.emplace_back(pOwner);
        }
        else if (!active && pIt != m_customCursors.end()) {
            m_customCursors.erase(pIt);
        }
        SetCursorVisible(!IsAppFocused() || (!m_isLocked && m_customCursors.empty()));
    }

    void Input::LockCursor(CursorLockInfo& info) {
        SR_TRACY_ZONE;
        SR_LOCK_GUARD;

    retry:
        info.id = SR_UTILS_NS::Random::Instance().UInt64();
        for (const auto& lock : m_cursorLocks[static_cast<uint32_t>(info.lockMode)]) {
            if (lock.id == info.id) {
                goto retry;
            }
        }

        m_cursorLocks[static_cast<uint32_t>(info.lockMode)].emplace_back(info);
    }

    void Input::UnlockCursor(const CursorLockInfo& info) {
        SR_TRACY_ZONE;
        SR_LOCK_GUARD;
        auto&& locks = m_cursorLocks[static_cast<uint32_t>(info.lockMode)];
        auto&& pIt = std::find_if(locks.begin(), locks.end(), [&info](const CursorLockInfo& lock) {
            return lock.id == info.id;
        });

        if (pIt != locks.end()) {
            locks.erase(pIt);
        } else {
            SRHalt("Failed to unlock cursor! Lock not found!");
        }
    }

    SR_MATH_NS::FVector2 Input::GetMousePos() const { return m_mouse; }

    void Input::SetMouseScroll(double_t xOffset, double_t yOffset) {
        m_mouseScrollCurrent = {(float_t)xOffset, (float_t)yOffset};
    }

    void Input::SetFocusedWindowRect(const std::optional<SR_MATH_NS::FRect>& rect) { m_focusedWindowRect = rect; }

    void Input::SetPlayMode(bool isPlayMode) { m_isPlayMode = isPlayMode; }

    void Input::AddTextEvent(InputTextEvent&& event) {
        SR_TRACY_ZONE;
        SR_LOCK_GUARD;
        constexpr size_t maxTextEvents = 16;
        if (m_textEvents.size() >= maxTextEvents) {
            m_textEvents.erase(m_textEvents.begin());
        }
        m_textEvents.emplace_back(std::move(event));
    }

    bool Input::IsPlayMode() const { return m_isPlayMode; }

    bool Input::IsAppFocused() const { return m_focusedWindowRect.has_value(); }

    bool Input::IsSystemInputActive() const { return m_isSystemInputEnabled && IsAppFocused(); }

    bool Input::IsCursorLocked() const { return GetActiveLock() != nullptr; }

    const CursorLockInfo* Input::GetActiveLock() const {
        if (!m_cursorLocks[static_cast<uint32_t>(CursorLockMode::Everywhere)].empty()) {
            return &m_cursorLocks[static_cast<uint32_t>(CursorLockMode::Everywhere)].back();
        }

        if (!m_cursorLocks[static_cast<uint32_t>(CursorLockMode::Editor)].empty() && !m_isPlayMode) {
            return &m_cursorLocks[static_cast<uint32_t>(CursorLockMode::Editor)].back();
        }

        if (!m_cursorLocks[static_cast<uint32_t>(CursorLockMode::PlayMode)].empty() && m_isPlayMode) {
            return &m_cursorLocks[static_cast<uint32_t>(CursorLockMode::PlayMode)].back();
        }

        return nullptr;
    }

    CursorLock::CursorLock(CursorLockMode lockMode, std::optional<SR_MATH_NS::FRect> lockRect)
        : Super()
        , m_isLock(true) {
        m_info.lockMode = lockMode;
        m_info.lockRect = lockRect;
        Input::Instance().LockCursor(m_info);
    }

    CursorLock::~CursorLock() {
        if (m_isLock) {
            m_isLock = false;
            Input::Instance().UnlockCursor(m_info);
        }
    };

    CursorLock::CursorLock(CursorLock&& other) noexcept {
        std::swap(m_isLock, other.m_isLock);
        std::swap(m_info, other.m_info);
    }

    CursorLock::CursorLock(const CursorLock& other) noexcept {
        m_isLock = other.m_isLock;
        m_info = other.m_info;
        if (m_isLock) {
            Input::Instance().LockCursor(m_info);
        }
    }

    CursorLock& CursorLock::operator=(CursorLock&& other) noexcept {
        if (this != &other) {
            std::swap(m_isLock, other.m_isLock);
            std::swap(m_info, other.m_info);
        }
        return *this;
    }

    CursorLock& CursorLock::operator=(const CursorLock& other) noexcept {
        if (this != &other) {
            if (m_isLock) {
                Input::Instance().UnlockCursor(m_info);
            }
            m_isLock = other.m_isLock;
            m_info = other.m_info;
            if (m_isLock) {
                Input::Instance().LockCursor(m_info);
            }
        }
        return *this;
    }

    void CursorLock::SetLockMode(CursorLockMode lockMode) {
        if (m_info.lockMode != lockMode) {
            if (m_isLock) {
                Input::Instance().UnlockCursor(m_info);
            }
            m_info.lockMode = lockMode;
            if (m_isLock) {
                Input::Instance().LockCursor(m_info);
            }
        }
    }

    void CursorLock::Lock() {
        if (!m_isLock) {
            m_isLock = true;
            Input::Instance().LockCursor(m_info);
        }
    }

    void CursorLock::Unlock() {
        if (m_isLock) {
            m_isLock = false;
            Input::Instance().UnlockCursor(m_info);
        }
    }

    void InputAccumulator::Accumulate() {
        SR_TRACY_ZONE;
        auto&& input = Input::Instance();
        m_frameKeyStates.emplace_back(input.GetKeyStates());
        m_mouseDragAccumulated += input.GetMouseDrag();
    }

    void InputAccumulator::Apply(uint32_t frames) {
        SR_TRACY_ZONE;
        if (frames == 0) {
            SRHalt("InputAccumulator::Apply() : frames cannot be zero!");
            return;
        }
        auto&& input = Input::Instance();
        m_mouseDragOriginal = input.GetMouseDrag();
        m_keyStatesOriginal = input.GetKeyStates();
        m_isApplied = true;
        m_mouseDragAccumulated += input.GetMouseDrag();
        input.SetMouseDrag(m_mouseDragAccumulated / static_cast<float_t>(frames));

        if (!m_frameKeyStates.empty()) {
            m_frameKeyStates.emplace_back(input.GetKeyStates());
            Input::KeyStates accumulatedKeyStates;
            memset(&accumulatedKeyStates, 0, sizeof(accumulatedKeyStates));

            for (const auto& keyStates : m_frameKeyStates) {
                for (size_t i = 0; i < accumulatedKeyStates.size(); ++i) {
                    accumulatedKeyStates[i] = static_cast<Input::State>(static_cast<uint8_t>(accumulatedKeyStates[i]) | static_cast<uint8_t>(keyStates[i]));
                }
            }
            input.SetKeyStates(accumulatedKeyStates);
        }
    }

    void InputAccumulator::Reset() {
        ResetKeyboard();
        m_mouseDragAccumulated = SR_MATH_NS::FVector2(0, 0);
        if (m_isApplied) {
            Input::Instance().SetMouseDrag(m_mouseDragOriginal);
            m_isApplied = false;
        }
    }

    void InputAccumulator::ResetKeyboard() {
        m_frameKeyStates.clear();
        if (m_isApplied) {
            Input::Instance().SetKeyStates(m_keyStatesOriginal);
        }
    }
} // namespace SR_UTILS_NS
