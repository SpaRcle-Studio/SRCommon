//
// Created by Monika on 14.11.2022.
//

#include <Utils/Platform/Platform.h>
#include <Utils/Common/StringFormat.h>
#include <Utils/FileSystem/FileSystem.h>
#include <Utils/Debug.h>
#include <Utils/Profile/TracyContext.h>
#include <Utils/Platform/Stacktrace.h>
#include <Utils/Common/Breakpoint.h>

#include <Utils/Platform/AndroidNativeAppGlue.h>
#include <Utils/Platform/AndroidInput.h>
#include <Utils/Platform/AndroidLifecycle.h>

#include <android/log.h>
#include <android/native_activity.h>
#include <android/configuration.h>
#include <cstdlib>

/// чтобы компилировался PhysX под android
extern "C" uint32_t android_getCpuCount() {
    long cores = sysconf(_SC_NPROCESSORS_CONF);
    return (cores > 0) ? static_cast<uint32_t>(cores) : 1;
}

namespace SR_UTILS_NS::Platform {
    static android_app* pAndroidInstance = nullptr;

    void InitSegmentationHandler() {

    }

    void SetCrashDumpDirectory(const SR_UTILS_NS::Path& directory) {

    }

    WindowProtocolType GetWindowProtocolType() {
        return WindowProtocolType::Mobile;
    }

    KeyboardState GetSystemKeyboardState() {
        if (auto&& overridden = GetOverriddenKeyboardState()) {
            return *overridden;
        }
        return GetAndroidKeyboardState();
    }

    bool IsConsoleFocused() {
        return true; /// always focused
    }

    void SetInstance(void* pInstance) {
        ResetAndroidLifecycle();
        WriteConsoleLog("Platform::SetInstance() : setting Android instance...");
        pAndroidInstance = reinterpret_cast<android_app*>(pInstance);
    }

    void SetCursorVisible(bool isVisible) {

    }

    MouseState GetMouseState() {
        if (auto&& overridden = GetOverriddenMouseState()) {
            return *overridden;
        }
        return GetAndroidMouseState();
    }

    void Unzip(const SR_UTILS_NS::Path& source, const SR_UTILS_NS::Path& destination, bool replace) {
        SRHaltOnce("Not yet implemented!");
    }

    void SetMousePos(const SR_MATH_NS::IVector2& pos) {

    }

    void OpenFile(const SR_UTILS_NS::Path& path, const String& args) {
        SRHaltOnce("Not implemented!");
    }

    bool IsRunningUnderDebugger() {
        FILE* pStatusFile = fopen("/proc/self/status", "r");
        if (!pStatusFile) {
            return false;
        }

        constexpr StringView tracerPidKey = "TracerPid:";

        bool isDebugged = false;
        char line[256];
        while (fgets(line, sizeof(line), pStatusFile)) {
            if (StringView(line).starts_with(tracerPidKey)) {
                isDebugged = atoi(line + tracerPidKey.size()) != 0;
                break;
            }
        }

        fclose(pStatusFile);

        return isDebugged;
    }

    void* GetInstance() {
        SRAssert(pAndroidInstance);
        return (void*)pAndroidInstance;
    }

    /*bool ReadFile(const Path& path, String& buffer) {
        StringView pathView = path.ToStringView();
        if (!RemoveAssetsPrefix(pathView)) {
            // Открываем файл в бинарном режиме и сразу получаем размер
            std::ifstream file(path.c_str(), std::ios::binary | std::ios::ate);
            if (!file) {
                return false;
            }

            const std::streamsize size = file.tellg();

            buffer.resize(static_cast<size_t>(size));
            file.seekg(0, std::ios::beg);
            if (!file.read(buffer.data(), size)) {
                return false;
            }

            return true;
        }

        AAsset* pAsset = AAssetManager_open(
                pAndroidInstance->activity->assetManager,
                pathView.data(),
                AASSET_MODE_STREAMING
        );

        if (!pAsset) {
            SR_WARN("Platform::ReadFile() : asset not found!\n\tPath: {}", pathView);
            return false;
        }

        const size_t len = AAsset_getLength(pAsset);
        buffer.resize(len);
        AAsset_read(pAsset, buffer.data(), len);
        AAsset_close(pAsset);

        return true;
    }*/

    void WriteMessage(int log, StringView msg) {
        const size_t maxLen = 1024;
        size_t len = msg.size();
        for (size_t i = 0; i < len; i += maxLen) {
            char buf[maxLen + 1];
            strncpy(buf, msg.data() + i, maxLen);
            buf[maxLen] = '\0';
            ((void)__android_log_print(log, "SpaRcle Engine", "%s", buf));
        }
    }

    void WriteConsoleLog(StringView msg) {
        WriteMessage(ANDROID_LOG_INFO, msg);
    }

    void WriteConsoleError(StringView msg) {
        WriteMessage(ANDROID_LOG_ERROR, msg);
    }

    void WriteConsoleWarn(StringView msg) {
        WriteMessage(ANDROID_LOG_WARN, msg);
    }

    void TextToClipboard(const String& text) {
        SRHaltOnce("Not implemented!");
    }

    void CopyFilesToClipboard(const Vector<SR_UTILS_NS::Path>& paths) {
        SRHaltOnce("Not implemented!");
    }

    void SetCurrentProcessDirectory(const SR_UTILS_NS::Path& directory) {
        SRHaltOnce("Not implemented!");
    }

    void PasteFilesFromClipboard(const SR_UTILS_NS::Path &topath) {
        SRHaltOnce("Not implemented!");
    }

    String GetClipboardText() {
        SRHaltOnce("Not implemented!");
        return String();
    }

    void DeInitializePlatform() {

    }

    void InitializePlatform() {
        ResetAndroidInput();
        SR_PLATFORM_NS::WriteConsoleLog("Platform::InitializePlatform() : initializing Android platform...\n");
    }

    void ClearClipboard() {
        SRHaltOnce("Not implemented!");
    }

    SR_MATH_NS::FVector2 GetMousePos() {
        return GetMouseState().position;
    }

    void Sleep(uint64_t milliseconds) {
        usleep(milliseconds * 1000);
    }

    bool SleepPrecise(uint64_t microseconds) {
        std::this_thread::sleep_for(std::chrono::microseconds(microseconds));
        return true;
    }

    uint64_t GetProcessUsedMemory() {
        FILE* pStatusFile = fopen("/proc/self/status", "r");
        if (!pStatusFile) {
            return 0;
        }

        constexpr StringView vmRssKey = "VmRSS:";

        uint64_t result = 0;
        char line[256];
        while (fgets(line, sizeof(line), pStatusFile)) {
            if (StringView(line).starts_with(vmRssKey)) {
                result = static_cast<uint64_t>(atoll(line + vmRssKey.size())) * 1024; // перевод из килобайт в байты
                break;
            }
        }

        fclose(pStatusFile);

        return result;
    }

    void SetThreadPriority(void *nativeHandle, ThreadPriority priority) {
        SRHaltOnce("Not implemented!");
    }

    void Terminate(bool isError) {
        if (isError) {
            std::abort();
        }
        std::exit(EXIT_SUCCESS);
    }

    void OpenWithAssociatedApp(const Path &filepath) {
        SRHaltOnce("Not implemented!");
    }

    Path::Type GetPathType(StringView path) {
        struct stat st{};
        if (stat(path.data(), &st) != 0) {
            if (path.empty()) {
                return Path::Type::Folder; // root of assets
            }

            // пробуем открыть как файл
            if (AAsset* asset = AAssetManager_open(pAndroidInstance->activity->assetManager, path.data(), AASSET_MODE_UNKNOWN)) {
                AAsset_close(asset);
                return Path::Type::File;
            }

            // пробуем открыть как директорию
            if (AAssetDir* dir = AAssetManager_openDir(pAndroidInstance->activity->assetManager, path.data())) {
                const char* name = AAssetDir_getNextFileName(dir);
                AAssetDir_close(dir);

                // если там что-то есть, значит это директория
                if (name) {
                    return Path::Type::Folder;
                }
            }

            return Path::Type::Undefined;
        }

        if (S_ISREG(st.st_mode) || S_ISLNK(st.st_mode)) {
            return Path::Type::File;
        }
        else if (S_ISDIR(st.st_mode)) {
            return Path::Type::Folder;
        }
        return Path::Type::Undefined;
    }

    Path GetApplicationPath() {
        /// У операционной системы Android нет папки с приложением,
        /// работа идет с упакованными ресурсами в assets
        return Path();
    }

    Path GetApplicationDirectory() {
        return GetApplicationPath();
    }

    Path GetUserDataDirectory() {
        return Path(pAndroidInstance->activity->internalDataPath);
    }

    Optional<Path> GetApplicationCachePath() {
        /// кеш лежит внутри ресурсов, как и на остальных платформах, а корень записи задаёт
        /// внутреннее хранилище приложения (см. GetApplicationDataPath)
        return {};
    }

    Optional<Path> GetApplicationDataPath() {
        return Path(pAndroidInstance->activity->internalDataPath);
    }

    Optional<Path> GetApplicationLogPath() {
        return Path(pAndroidInstance->activity->externalDataPath);
    }

    uint32_t GetCurrentProcessId() {
        return static_cast<uint32_t>(::getpid());
    }

    String GetApplicationName() {
        return "SREngine";
    }

    bool FileIsHidden(const Path &path) {
        SRHaltOnce("Not implemented!");
        return false;
    }

    void SelfOpen() {
        SRHaltOnce("Not implemented!");
    }

    bool IsAbsolutePath(const StringView path) {
        return !path.empty() && path[0] == '/';
    }

    SR_MATH_NS::UVector2 GetScreenResolution() {
        const auto state = AcquireAndroidWindowSnapshot();
        SR_MATH_NS::UVector2 size(0, 0);
        if (state.window) {
            const int32_t width = ANativeWindow_getWidth(state.window);
            const int32_t height = ANativeWindow_getHeight(state.window);
            if (width > 0 && height > 0) {
                size = SR_MATH_NS::UVector2(width, height);
            }
        }
        ReleaseAndroidWindow(state.window);
        return size;
    }

    String GetSystemLanguage() {
        AConfiguration* config = AConfiguration_new();
        AConfiguration_fromAssetManager(
            config,
            pAndroidInstance->activity->assetManager
        );

        /// без завершающего нуля; язык не задан - нули
        char code[2] = {};
        AConfiguration_getLanguage(config, code);
        AConfiguration_delete(config);

        return code[0] != '\0' ? String(StringView(code, 2)) : String();
    }

    double_t GetScreenDPI() {
        AConfiguration* config = AConfiguration_new();
        AConfiguration_fromAssetManager(
            config,
            pAndroidInstance->activity->assetManager
        );

        const int32_t dpi = AConfiguration_getDensity(config);
        AConfiguration_delete(config);

        if (dpi == ACONFIGURATION_DENSITY_DEFAULT || dpi == ACONFIGURATION_DENSITY_ANY) {
            return 160.0;
        }

        return static_cast<double_t>(dpi);
    }

    void SetEnvironmentVar(StringView name, StringView value) {
        const String nameString(name);
        const String valueString(value);
        setenv(nameString.c_str(), valueString.c_str(), 1);
    }

    String ExecuteCommand(const String& command, const Vector<String>& env) {
        SRHaltOnce("Not implemented!");
        return String();
    }

    bool DownloadFile(const String& url, const Path& outputPath) {
        SRHaltOnce("Not implemented!");
        return false;
    }

    void ConfineCursor() {
        SRHaltOnce("Not implemented!");
    }

    void ReleaseCursorConfinement() {
        SRHaltOnce("Not implemented!");
    }

    PlatformType GetType() {
        return PlatformType::Android;
    }

    void ShowWindow(void* pHandle, ShowWindowActionType action) {

    }

    void* LoadLibraryModule(const Path& path) {
        SRHaltOnce("Not implemented!");
        return nullptr;
    }

    bool UnloadLibraryModule(void* pLibrary) {
        SRHaltOnce("Not implemented!");
        return false;
    }

    void* GetLibraryFunctionAddress(void* pLibrary, const char* pFunctionName) {
        SRHaltOnce("Not implemented!");
        return nullptr;
    }

    bool IsLibraryModuleLoaded(const Path& path) {
        SRHaltOnce("Not implemented!");
        return false;
    }

    Vector<SR_MATH_NS::UVector2> GetScreenResolutions() {
        Vector<SR_MATH_NS::UVector2> resolutions;

        const auto size = GetScreenResolution();
        if (!size.HasZero()) {
            resolutions.emplace_back(size);
        }

        return resolutions;
    }
}

