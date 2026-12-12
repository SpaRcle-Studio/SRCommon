//
// Created by Nikita on 30.12.2020.
//

#ifndef SR_ENGINE_INPUT_SYSTEM_H
#define SR_ENGINE_INPUT_SYSTEM_H

#include <Utils/Common/PassKey.h>
#include <Utils/Common/Singleton.h>
#include <Utils/Common/SubscriptionHolder.h>
#include <Utils/Input/KeyCodes.h>
#include <Utils/Math/Rect.h>
#include <Utils/Math/Vector2.h>
#include <Utils/Types/String.h>

namespace SR_UTILS_NS {
    SR_ENUM_NS_CLASS_T(CursorLockMode, uint8_t, Everywhere, Editor, PlayMode);

    struct SR_COMMON_DLL_API CursorLockInfo {
        std::optional<SR_MATH_NS::FRect> lockRect;
        CursorLockMode lockMode = CursorLockMode::Everywhere;
        uint64_t id = 0;
    };

    struct SR_COMMON_DLL_API InputTextEvent {
        char text[256];
        uint8_t length = 0;
        void* pSource = nullptr;

        SR_NODISCARD std::string_view GetText() const;
        void SetText(std::string_view text);
    };

    static const StringAtom INPUT_TEXT_EVENT_DATA_ID = "InputTextEventData";
    static const StringAtom INPUT_TEXT_EVENT_ID = "InputTextEvent";

    /// @noCopyable @noMovable
    class SR_COMMON_DLL_API Input : public Singleton<Input>, public SubscriptionHolder, public SRClass {
        SR_CLASS()
        SR_REGISTER_SINGLETON(Input)
    public:
        enum class State : uint8_t {
            UnPressed = 0,
            Down = 1 << 0,
            Pressed = 1 << 1,
            Up = 1 << 2
        };
        using KeyStates = std::array<State, 256>;
    public:
        void SetMouseScroll(double_t xOffset, double_t yOffset);
        void SetFocusedWindowRect(const std::optional<SR_MATH_NS::FRect>& rect);

        void Update(float_t dt);
        void Reload();
        void ResetMouse();
        void SetMouseDrag(const SR_MATH_NS::FVector2& drag);
        void SetKeyStates(const KeyStates& states);
        void SetCustomCursorActive(const void* pOwner, bool active);

        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FVector2 GetMouseDrag();
        /// Сдвиг курсора в пикселях экрана, без приведения к 96 DPI (перемещение окон, события виджетов)
        SR_NODISCARD SR_MATH_NS::FVector2 GetMouseDragPixels() const noexcept { return m_mouseDragPixels; }
        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FVector2 GetMousePos() const;
        /// @method @evaluate
        SR_NODISCARD bool HasDeviceGravity() const;
        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FVector2 GetDeviceGravity() const;
        /// @method @evaluate
        SR_NODISCARD bool IsPlayMode() const;
        /// @method @evaluate
        SR_NODISCARD bool IsAppFocused() const;
        /// @method @evaluate
        SR_NODISCARD int32_t GetMouseWheel() const;
        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FVector2 GetMouseScroll() const { return m_mouseScroll; }
        /// @method @evaluate
        SR_NODISCARD bool IsCursorLocked() const;

        /// @method @evaluate
        bool GetMouseDown(MouseCode code);
        /// @method @evaluate
        bool GetMouseUp(MouseCode code);
        /// @method @evaluate
        bool GetMouse(MouseCode code);

        /// @method @evaluate
        bool GetKeyDown(KeyCode key);
        /// @method @evaluate
        bool GetKeyUp(KeyCode key);
        /// @method @evaluate
        bool GetKey(KeyCode key);

        SR_NODISCARD KeyStates GetKeyStates() const { return m_keys; }

        /// Ввод текста забирает клавиатуру: GetKey* (игра, навигация UI) возвращают false, пока владелец
        /// не отпустит её; владелец читает клавиши через *Raw. Мышь не захватывается
        void CaptureKeyboard(const void* pOwner);
        void ReleaseKeyboard(const void* pOwner);
        /// @method @evaluate
        SR_NODISCARD bool IsKeyboardCaptured() const { return m_pKeyboardOwner != nullptr; }
        /// Состояние клавиши без учета захвата клавиатуры
        /// @method @evaluate
        SR_NODISCARD bool GetKeyDownRaw(KeyCode key) const;
        /// @method @evaluate
        SR_NODISCARD bool GetKeyRaw(KeyCode key) const;

        /// Текст, набранный за кадр (UTF-8, раскладка учтена), без управляющих символов
        /// @method @evaluate
        SR_NODISCARD const String& GetTextInput() const noexcept { return m_frameText; }
        /// Номер кадра ввода: отличает ввод кадра, в котором что-то началось, от следующих
        SR_NODISCARD uint64_t GetUpdateIndex() const noexcept { return m_updateIndex; }

        void LockCursor(CursorLockInfo& info);
        void UnlockCursor(const CursorLockInfo& info);

        void SetPlayMode(bool isPlayMode);
        void AddTextEvent(InputTextEvent&& event);

        /// Без системного ввода (--no-system-input) клавиатура, мышь и колесо ОС не читаются и курсор не захватывается
        void SetSystemInputEnabled(bool isEnabled) { m_isSystemInputEnabled = isEnabled; }
        SR_NODISCARD bool IsSystemInputEnabled() const { return m_isSystemInputEnabled; }
        /// Ввод ОС читается: включен и окно приложения в фокусе
        SR_NODISCARD bool IsSystemInputActive() const;

        /// Виртуальный ввод: нажатия складываются с системными и действуют без фокуса окна.
        /// Нажатия считаются: клавиша отпущена, когда каждое нажатие отпущено
        void SetVirtualKey(KeyCode key, bool isPressed);
        void ReleaseVirtualKeys();
        /// Прибавляется к сдвигу мыши и прокрутке следующего кадра
        void AddVirtualMouseDrag(const SR_MATH_NS::FVector2& drag);
        void AddVirtualMouseScroll(const SR_MATH_NS::FVector2& scroll);

    private:
        void SetCursorVisible(bool isVisible);
        void Reset();
        void SetState(uint16_t keyIndex, State state);
        SR_NODISCARD bool IsKeyCaptured(KeyCode key) const;
        void UpdateMouse(float_t dt);
        void UpdateKeyboard();

        SR_NODISCARD const CursorLockInfo* GetActiveLock() const;

    private:
        std::array<Vector<CursorLockInfo>, 3> m_cursorLocks;
        Vector<InputTextEvent> m_textEvents;
        Vector<const void*> m_customCursors;
        const void* m_pKeyboardOwner = nullptr;
        String m_frameText;
        uint64_t m_updateIndex = 0;

        SR_MATH_NS::FVector2 m_mouseDrag;
        SR_MATH_NS::FVector2 m_mouseDragPixels;
        float_t m_mouseDragDPIScale = 0.f;
        SR_MATH_NS::FVector2 m_mouse;
        SR_MATH_NS::FVector2 m_mousePrev;
        SR_MATH_NS::FVector2 m_mouseScroll;
        SR_MATH_NS::FVector2 m_mouseScrollCurrent;

        std::optional<SR_MATH_NS::FRect> m_focusedWindowRect;

        std::array<uint8_t, 256> m_virtualKeys = {};
        std::atomic<bool> m_isSystemInputEnabled = true;
        SR_MATH_NS::FVector2 m_virtualMouseDrag;
        SR_MATH_NS::FVector2 m_virtualMouseScroll;

        std::atomic<bool> m_init = false;
        std::atomic<bool> m_isLocked = false;
        std::atomic<bool> m_isVisible = true;
        std::atomic<bool> m_isPlayMode = false;

        KeyStates m_keys = {};
    };

    class SR_COMMON_DLL_API CursorLock : public Serializable {
        using Super = Serializable;
        SR_CLASS()
    public:
        CursorLock() = default;
        explicit CursorLock(CursorLockMode lockMode, std::optional<SR_MATH_NS::FRect> lockRect = std::nullopt);
        ~CursorLock() override;

        CursorLock(CursorLock&& other) noexcept;
        CursorLock(const CursorLock& other) noexcept;
        CursorLock& operator=(CursorLock&& other) noexcept;
        CursorLock& operator=(const CursorLock& other) noexcept;

        /// @method
        void SetLockMode(CursorLockMode lockMode);
        /// @method
        void Lock();
        /// @method
        void Unlock();

    private:
        CursorLockInfo m_info;
        bool m_isLock = false;
    };

    class SR_COMMON_DLL_API InputAccumulator {
    public:
        InputAccumulator() = default;
        ~InputAccumulator() = default;

    public:
        void Accumulate();
        void Apply(uint32_t frames);
        void Reset();
        void ResetKeyboard();

        SR_NODISCARD bool IsEmpty() const { return m_frameKeyStates.empty(); }

    private:
        Vector<Input::KeyStates> m_frameKeyStates;
        SR_MATH_NS::FVector2 m_mouseDragAccumulated;
        SR_MATH_NS::FVector2 m_mouseDragOriginal;
        Input::KeyStates m_keyStatesOriginal;
        bool m_isApplied = false;

    };
} // namespace SR_UTILS_NS

#endif // SR_ENGINE_INPUT_SYSTEM_H
