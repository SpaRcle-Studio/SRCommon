//
// Created by Monika on 17.03.2022.
//

#ifndef SR_ENGINE_UTILS_PLATFORM_H
#define SR_ENGINE_UTILS_PLATFORM_H

#include <Utils/Common/ThreadUtils.h>
#include <Utils/FileSystem/Path.h>
#include <Utils/Math/Vector2.h>
#include <Utils/Platform/PlatformType.h>
#include <Utils/Types/Optional.h>

#ifdef SR_WIN32
    #define SR_GMTIME(time, calendar) (gmtime_s(&(calendar), &(time)) == 0)
    #define SR_LOCALTIME(time, calendar) (localtime_s(&(calendar), &(time)) == 0)
    #define SR_TIMEGM(calendar) _mkgmtime(&(calendar))
#else
    #define SR_GMTIME(time, calendar) (gmtime_r(&(time), &(calendar)) != nullptr)
    #define SR_LOCALTIME(time, calendar) (localtime_r(&(time), &(calendar)) != nullptr)
    #define SR_TIMEGM(calendar) timegm(&(calendar))
#endif

namespace SR_UTILS_NS {
    enum class KeyCode : uint8_t;
}

namespace SR_UTILS_NS::Platform {
    SR_ENUM_NS_CLASS_T(WindowProtocolType, uint8_t,
        Unknown,
        Mobile,
        WinAPI,
        X11,
        Wayland,
        MirSocket,
        Web
    );

    SR_ENUM_NS_CLASS_T(ShowWindowActionType, uint8_t,
        Show,
        Hide,
        Minimize,
        Maximize,
        Restore
    )

    SR_ENUM_NS_CLASS_T(BuildType, uint8_t,
        Unknown,
        Debug,
        Release
    )

    SR_MAYBE_UNUSED static bool IsCompiledUnderMSVC() {
#ifdef SR_MSVC
        return true;
#else
        return false;
#endif
    }

    struct FileMetadata {
        uint64_t lastWriteTime = SR_UINT64_MAX;
    };

    struct SR_COMMON_DLL_API KeyboardState {
        bool keyStates[256]{false};
        void Set(KeyCode key, bool isPressed);
        bool Get(KeyCode key) const;
    };

    struct ApplicationInfo {
        String name;
        String project;
        String organization;
        String version;
        String engineVersion;
    };

    struct MouseState {
        SR_MATH_NS::FVector2 position;
        /**
           0 - Left, 1 - Right, 2 - Middle,
           3 - X1,
           4 - X2
        */
        bool buttonStates[5]{false, false, false, false, false};
        bool GetButton(size_t index) const {
            if (index >= COUNT) {
                SRHalt("MouseState::GetButton() : index out of range!");
                return false;
            }
            return buttonStates[index];
        }

        static constexpr uint32_t COUNT = 5;
    };

    extern std::mutex g_platformLogMutex;

    SR_COMMON_DLL_API extern void SetApplicationInfo(const ApplicationInfo& info);
    SR_COMMON_DLL_API extern void ResetApplicationInfo();
    SR_COMMON_DLL_API extern const ApplicationInfo& GetApplicationInfo();
    SR_COMMON_DLL_API extern void SetOverriddenMouseState(const Optional<MouseState>& mouseState);
    SR_COMMON_DLL_API extern Optional<MouseState> GetOverriddenMouseState();
    SR_COMMON_DLL_API extern void SetOverriddenKeyboardState(const Optional<KeyboardState>& keyboardState);
    SR_COMMON_DLL_API extern Optional<KeyboardState> GetOverriddenKeyboardState();

    SR_NORETURN SR_COMMON_DLL_API extern void Terminate(bool isError = true);

    SR_COMMON_DLL_API extern void RegisterApplication();
    SR_COMMON_DLL_API extern void InitializePlatform();
    SR_COMMON_DLL_API extern void DeInitializePlatform();
    SR_COMMON_DLL_API extern void InitSegmentationHandler();
    SR_COMMON_DLL_API extern void SetCrashDumpDirectory(const SR_UTILS_NS::Path& directory);
    SR_COMMON_DLL_API extern void SetInstance(void* pInstance);
    SR_COMMON_DLL_API extern void* GetInstance();
    SR_COMMON_DLL_API extern BuildType GetBuildType();
    SR_COMMON_DLL_API extern PlatformType GetType();
    SR_COMMON_DLL_API extern WindowProtocolType GetWindowProtocolType();
    SR_COMMON_DLL_API extern bool IsMobilePlatform();
    SR_COMMON_DLL_API extern bool IsSupportThreads();
    SR_COMMON_DLL_API extern void ShowWindow(void* pHandle, ShowWindowActionType action);

    SR_COMMON_DLL_API extern String ExecuteCommand(const String& command, const Vector<String>& env = {});
    SR_COMMON_DLL_API extern void SetEnvironmentVar(StringView name, StringView value);
    SR_COMMON_DLL_API extern void TextToClipboard(const String& text);
    SR_COMMON_DLL_API extern void CopyFilesToClipboard(const Vector<SR_UTILS_NS::Path>& paths);
    SR_COMMON_DLL_API extern void SetCurrentProcessDirectory(const SR_UTILS_NS::Path& directory);
    SR_COMMON_DLL_API extern void PasteFilesFromClipboard(const SR_UTILS_NS::Path& topath);
    SR_COMMON_DLL_API extern void ClearClipboard();
    SR_COMMON_DLL_API extern void Sleep(uint64_t milliseconds);
    /// Сон с точностью около полумиллисекунды: Sleep на Windows округляется до системного тика (до 15.6 мс).
    /// false - точного таймера нет, поток не спал
    SR_COMMON_DLL_API extern bool SleepPrecise(uint64_t microseconds);
    SR_COMMON_DLL_API extern void WriteConsoleLog(StringView msg);
    SR_COMMON_DLL_API extern void WriteConsoleError(StringView msg);
    SR_COMMON_DLL_API extern void WriteConsoleWarn(StringView msg);
    SR_COMMON_DLL_API extern void SelfOpen();
    SR_COMMON_DLL_API extern void OpenFile(const SR_UTILS_NS::Path& path, const String& args);
    SR_COMMON_DLL_API extern void Unzip(const SR_UTILS_NS::Path& source, const SR_UTILS_NS::Path& destination, bool replace = true);
    SR_COMMON_DLL_API extern void OpenWithAssociatedApp(const Path& filepath);
    SR_COMMON_DLL_API extern bool CreateDirectories(StringView path);
    SR_COMMON_DLL_API extern bool IsFileExists(StringView path);
    SR_COMMON_DLL_API extern bool OpenFileStream(std::fstream& stream, StringView path, std::ios::openmode mode);
    SR_COMMON_DLL_API extern bool FlushFileToDisk(StringView path);
    SR_COMMON_DLL_API extern bool ReplaceFileAtomic(StringView source, StringView destination);
    /// Путь в UTF-8
    SR_COMMON_DLL_API extern bool RemoveFile(StringView path);
    SR_COMMON_DLL_API extern String FormatLocalDateTime(const std::tm& calendar);
    SR_COMMON_DLL_API extern bool IsDirectoryExists(StringView path);
    SR_COMMON_DLL_API extern bool DownloadFile(const String& url, const SR_UTILS_NS::Path& outputPath);
    SR_COMMON_DLL_API extern void* LoadLibraryModule(const Path& path);
    SR_COMMON_DLL_API extern bool UnloadLibraryModule(void* pLibrary);
    SR_COMMON_DLL_API extern void* GetLibraryFunctionAddress(void* pLibrary, const char* pFunctionName);
    SR_COMMON_DLL_API extern bool IsLibraryModuleLoaded(const Path& path);
    SR_COMMON_DLL_API extern void SetApplicationMainLoop(bool(*mainLoop)(void*), void* pApplication);

    SR_COMMON_DLL_API extern Path::Type GetPathType(StringView path);
    SR_COMMON_DLL_API extern uint64_t GetProcessUsedMemory();
    SR_COMMON_DLL_API extern uint32_t GetCurrentProcessId();
    SR_COMMON_DLL_API extern SR_MATH_NS::FVector2 GetMousePos();
    SR_COMMON_DLL_API extern MouseState GetMouseState();
    SR_COMMON_DLL_API extern KeyboardState GetSystemKeyboardState();
    SR_COMMON_DLL_API extern String GetClipboardText();
    SR_COMMON_DLL_API extern Path GetApplicationResourcesPath();
    SR_COMMON_DLL_API extern Path GetApplicationPath();
    SR_COMMON_DLL_API extern Path GetApplicationDirectory();
    SR_COMMON_DLL_API extern Path GetApplicationUserDataDirectory();
    SR_COMMON_DLL_API extern Path GetUserDataDirectory();
    /// Временная папка пользователя (Windows - GetTempPathW, иначе TMPDIR или /tmp); не зависит от имени приложения
    SR_COMMON_DLL_API extern Path GetTempDirectory();
    SR_COMMON_DLL_API extern String GetApplicationName();
    SR_COMMON_DLL_API extern SR_MATH_NS::UVector2 GetScreenResolution();
    /// Двухбуквенный код языка системы ("ru"); пусто - неизвестен
    SR_COMMON_DLL_API extern String GetSystemLanguage();
    SR_COMMON_DLL_API extern double_t GetScreenDPI();
    SR_COMMON_DLL_API extern Vector<SR_MATH_NS::UVector2> GetScreenResolutions();
    SR_COMMON_DLL_API extern bool FileIsHidden(const Path& path);
    SR_COMMON_DLL_API extern bool IsAbsolutePath(const StringView path);
    SR_COMMON_DLL_API extern bool IsRunningUnderDebugger();
    SR_COMMON_DLL_API extern Optional<Path> GetApplicationCachePath();
    /// Папка, в которую приложение может писать. На платформах, где рядом с исполняемым файлом
    /// писать нельзя (например, android), ресурсы монтируются только на чтение, а всё изменяемое
    /// уходит в этот путь.
    SR_COMMON_DLL_API extern Optional<Path> GetApplicationDataPath();
    SR_COMMON_DLL_API extern Optional<Path> GetApplicationLogPath();

    SR_COMMON_DLL_API extern void SetMousePos(const SR_MATH_NS::IVector2& pos);
    SR_COMMON_DLL_API extern void SetCursorVisible(bool isVisible);
    SR_COMMON_DLL_API extern void ConfineCursor(); // TODO: add ability to confine cursor to a specific window
    SR_COMMON_DLL_API extern void ReleaseCursorConfinement(); // TODO: add ability to confine cursor to a specific window
    SR_COMMON_DLL_API extern void SetThreadPriority(void* nativeHandle, ThreadPriority priority);
    SR_COMMON_DLL_API extern void CopyPermissions(const SR_UTILS_NS::Path& source, const SR_UTILS_NS::Path& destination);
    SR_COMMON_DLL_API extern bool SetExecutablePermission(const SR_UTILS_NS::Path& path);
    /// Writes .ico data into the executable resources (Windows host only).
    SR_COMMON_DLL_API extern bool SetExecutableIcon(const SR_UTILS_NS::Path& executable, SR_UTILS_NS::StringView icon);

    SR_COMMON_DLL_API extern void AccumulateMouseDelta(const SR_MATH_NS::FVector2& delta);
    SR_COMMON_DLL_API extern SR_MATH_NS::FVector2 ConsumeAccumulatedMouseDelta();
    SR_COMMON_DLL_API extern void SetCursorLockActive(bool active);
    SR_COMMON_DLL_API extern bool IsCursorLockActive();

#ifdef SR_EMSCRIPTEN
    SR_COMMON_DLL_API extern void SetWebApplicationShutdownCallback(void(*callback)());
    struct WebTouchPoint {
        uint32_t id = 0;
        SR_MATH_NS::FVector2 position;
        float_t pressure = 0.f;
    };
    SR_COMMON_DLL_API extern Vector<WebTouchPoint> GetWebTouchPoints();
    /// The engine canvas is an ordinary DOM element, so it is not necessarily placed at the
    /// top-left corner of the page. Browser events report viewport ("client") coordinates,
    /// which must be mapped into canvas-local space before they can be used as input.
    SR_COMMON_DLL_API extern SR_MATH_NS::FVector2 WebClientToCanvasPos(float_t clientX, float_t clientY);
    /// True while the page focus is inside an editable element of the surrounding site
    /// (<input>, <textarea>, contenteditable), where the engine must not consume keyboard input.
    SR_COMMON_DLL_API extern bool IsWebEditableElementFocused();
    /// В браузере нет командной строки, поэтому её роль играет query-строка адреса:
    /// `index.html?headless&run-scene=Scenes/Test.scene`. Возвращает уже раскодированные
    /// токены в том же виде, в котором они пришли бы в argv.
    SR_COMMON_DLL_API extern Vector<String> GetWebCommandLineArgs();
#endif

#ifdef SR_LINUX
    struct WaylandPlatformCallbacks {
        void* pUserData = nullptr;
        void (*SetCursorVisible)(void* pUserData, bool isVisible) = nullptr;
        void (*ShowWindow)(void* pUserData, void* pHandle, ShowWindowActionType action) = nullptr;
        void (*TextToClipboard)(void* pUserData, const String& text) = nullptr;
        String (*GetClipboardText)(void* pUserData) = nullptr;
        void (*ClearClipboard)(void* pUserData) = nullptr;
        void (*CopyFilesToClipboard)(void* pUserData, const Vector<Path>& paths) = nullptr;
        void (*PasteFilesFromClipboard)(void* pUserData, const Path& destination) = nullptr;
        SR_MATH_NS::UVector2 (*GetScreenResolution)(void* pUserData) = nullptr;
        Vector<SR_MATH_NS::UVector2> (*GetScreenResolutions)(void* pUserData) = nullptr;
        double_t (*GetScreenDPI)(void* pUserData) = nullptr;
    };

    SR_COMMON_DLL_API extern void SetWaylandPlatformCallbacks(const WaylandPlatformCallbacks& callbacks);
    SR_COMMON_DLL_API extern void ResetWaylandPlatformCallbacks(const void* pUserData);
#endif
} // namespace SR_UTILS_NS::Platform

#endif // SR_ENGINE_UTILS_PLATFORM_H
