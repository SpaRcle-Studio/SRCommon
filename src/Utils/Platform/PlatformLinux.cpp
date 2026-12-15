//
// Created by innerviewer on 05.11.2023.
//

#include <Utils/Platform/Platform.h>
#include <Utils/Common/StringFormat.h>
#include <Utils/Common/Breakpoint.h>
#include <Utils/Common/StringFormat.h>
#include <Utils/Debug.h>
#include <Utils/FileSystem/FileSystem.h>
#include <Utils/Platform/Platform.h>
#include <Utils/Platform/Stacktrace.h>

#include <X11/Xlib-xcb.h>
#include <X11/Xlib.h>

#include <X11/extensions/Xrandr.h>
// #include <X11/extensions/XInput.h>
#include <X11/extensions/Xfixes.h>
#include <X11/extensions/shapeconst.h>

#include <xcb/randr.h>

#include <dlfcn.h>
#include <errno.h>

#include <fcntl.h>
#include <spawn.h>
#include <termios.h>
#include <unistd.h>

#include <Utils/Platform/XKeySymToKeyCode.h>

#include <sys/sendfile.h>
#include <sys/wait.h>

#include <climits>

namespace SR_PLATFORM_NS {
    static Display* gLinuxPlatformDisplayPtr = nullptr;

    static std::mutex g_mouseDeltaMutex;
    static SR_MATH_NS::FVector2 g_accumulatedMouseDelta = {};
    static std::atomic<bool> g_waylandCursorLockActive = false;

    void AccumulateMouseDelta(const SR_MATH_NS::FVector2& delta) {
        std::lock_guard lock(g_mouseDeltaMutex);
        g_accumulatedMouseDelta += delta;
    }

    SR_MATH_NS::FVector2 ConsumeAccumulatedMouseDelta() {
        std::lock_guard lock(g_mouseDeltaMutex);
        auto delta = g_accumulatedMouseDelta;
        g_accumulatedMouseDelta = {};
        return delta;
    }

    void SetCursorLockActive(bool active) { g_waylandCursorLockActive.store(active); }

    bool IsCursorLockActive() { return g_waylandCursorLockActive.load(); }

    void SegmentationHandler(int sig) {
        const auto stacktrace = SR_UTILS_NS::GetStacktrace();
        WriteConsoleError("Crash stacktrace: \n" + stacktrace);
        SR_UTILS_NS::Debug::Instance().FlushOnCrash("Crash stacktrace: \n" + stacktrace);
        Breakpoint();
        exit(1);
    }

    bool IsConsoleFocused() {
        SRHaltOnce("Not implemented!");
        return true;
    }

    void SetCursorVisible(bool isVisible) {
        if (!gLinuxPlatformDisplayPtr) {
            gLinuxPlatformDisplayPtr = XOpenDisplay(nullptr);
        }

        if (!gLinuxPlatformDisplayPtr) {
            SR_ERROR("Platform::SetMousePos() : failed to open display.");
            return;
        }

        Window root = DefaultRootWindow(gLinuxPlatformDisplayPtr);

        if (isVisible) {
            XFixesShowCursor(gLinuxPlatformDisplayPtr, root);
        } else {
            XFixesHideCursor(gLinuxPlatformDisplayPtr, root);
        }

        XSync(gLinuxPlatformDisplayPtr, false);
    }

    void StdHandler() { SegmentationHandler(1); }

    uint32_t GetCurrentProcessId() { return static_cast<uint32_t>(::getpid()); }

    void InitSegmentationHandler() {
        signal(SIGSEGV, SegmentationHandler);
        std::set_terminate(StdHandler);
    }

    void SetCrashDumpDirectory(const SR_UTILS_NS::Path& directory) {

    }

    WindowProtocolType GetWindowProtocolType() {
        if (std::getenv("WAYLAND_DISPLAY")) {
            return WindowProtocolType::Wayland;
        }
        if (std::getenv("DISPLAY")) {
            return WindowProtocolType::X11;
        }
        if (std::getenv("MIR_SOCKET")) {
            return WindowProtocolType::MirSocket;
        }
        return WindowProtocolType::Unknown;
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

    void OpenFile(const SR_UTILS_NS::Path& path, const String& args) {
        String command;
        if (path.IsAbs()) {
            command = path.ToStringRef() + " " + args;
        } else {
            command = "./" + path.ToStringRef() + " " + args;
        }

        system(command.c_str());
    }

    void Unzip(const SR_UTILS_NS::Path& source, const SR_UTILS_NS::Path& destination, bool replace) {
        String command;
        if (source.GetExtensionView() == "zip") {
            if (replace) {
                command = "unzip -q -o " + source.ToStringRef() + " -d " + destination.ToStringRef();
            } else {
                command = "unzip -q -n" + source.ToStringRef() + " -d " + destination.ToStringRef();
            }

            system(command.c_str());
        } else if (source.GetExtensionView() == "tar" || source.GetExtensionView() == "gz") {
            // TODO: Find a way to use 'replace' variable here.
            command += "tar -xf " + source.ToStringRef() + " -C " + destination.ToStringRef();
            system(command.c_str());
        } else {
            SR_WARN("Platform::Unzip() : unknown file extension. Path: '{}'", source.ToString());
        }
    }

    void CopyPermissions(const SR_UTILS_NS::Path& source, const SR_UTILS_NS::Path& destination) {
        auto&& currentHandle = open(source.c_str(), O_RDONLY);
        auto&& destinationHandle = open(destination.c_str(), O_RDONLY);

        if (currentHandle == -1 || destinationHandle == -1) {
            SR_ERROR("Platform::CopyPermissions() : failed to open file handles!\n\tSource: {}\n\tDestination: {}\n\tError: {}",
                source.ToStringView(), destination.ToStringView(), SR_UTILS_NS::GetErrorString(errno));

            if (currentHandle != -1) {
                close(currentHandle);
            }
            if (destinationHandle != -1) {
                close(destinationHandle);
            }
            return;
        }

        struct stat fst{};
        if (fstat(currentHandle, &fst) == 0) {
            /// смена владельца доступна только root, поэтому её неудача не является ошибкой
            (void)fchown(destinationHandle, fst.st_uid, fst.st_gid);

            if (fchmod(destinationHandle, fst.st_mode) != 0) {
                SR_ERROR("Platform::CopyPermissions() : failed to copy file mode!\n\tDestination: {}\n\tError: {}",
                    destination.ToStringView(), SR_UTILS_NS::GetErrorString(errno));
            }
        }
        else {
            SR_ERROR("Platform::CopyPermissions() : failed to stat source file!\n\tSource: {}\n\tError: {}",
                source.ToStringView(), SR_UTILS_NS::GetErrorString(errno));
        }

        close(currentHandle);
        close(destinationHandle);
    }

    bool SetExecutablePermission(const SR_UTILS_NS::Path& path) {
        struct stat fileStat{};
        if (stat(path.c_str(), &fileStat) != 0) {
            SR_ERROR("Platform::SetExecutablePermission() : failed to stat file!\n\tPath: {}\n\tError: {}",
                path.ToStringView(), SR_UTILS_NS::GetErrorString(errno));
            return false;
        }

        if (chmod(path.c_str(), fileStat.st_mode | S_IXUSR | S_IXGRP | S_IXOTH) != 0) {
            SR_ERROR("Platform::SetExecutablePermission() : failed to change file mode!\n\tPath: {}\n\tError: {}",
                path.ToStringView(), SR_UTILS_NS::GetErrorString(errno));
            return false;
        }

        return true;
    }

    void* GetInstance() {
        SRHaltOnce("Not implemented!");
        return nullptr;
    }

    void SetInstance(void* pInstance) { SRHaltOnce("Not implemented!"); }

    void SetMousePos(const SR_MATH_NS::IVector2& pos) {
        if (!gLinuxPlatformDisplayPtr) {
            gLinuxPlatformDisplayPtr = XOpenDisplay(nullptr);
        }

        if (!gLinuxPlatformDisplayPtr) {
            SR_ERROR("Platform::SetMousePos() : failed to open display.");
            return;
        }

        Window root = DefaultRootWindow(gLinuxPlatformDisplayPtr);
        XSelectInput(gLinuxPlatformDisplayPtr, root, KeyReleaseMask);

        XWarpPointer(gLinuxPlatformDisplayPtr, None, root, 0, 0, 0, 0, pos.x, pos.y);

        XFlush(gLinuxPlatformDisplayPtr);
    }

    void ConfineCursor() {
        if (!gLinuxPlatformDisplayPtr) {
            gLinuxPlatformDisplayPtr = XOpenDisplay(nullptr);
        }

        Window root = DefaultRootWindow(gLinuxPlatformDisplayPtr);

        XGrabPointer(
            gLinuxPlatformDisplayPtr, root,
            False, // owner_events
            ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
            GrabModeAsync, // pointer_mode
            GrabModeAsync, // keyboard_mode
            root,          // confine_to (the window to confine pointer to)
            None,          // cursor (use current cursor)
            CurrentTime
        );
    }

    void ReleaseCursorConfinement() {
        if (!gLinuxPlatformDisplayPtr) {
            gLinuxPlatformDisplayPtr = XOpenDisplay(nullptr);
        }

        XUngrabPointer(gLinuxPlatformDisplayPtr, CurrentTime);
    }

    void ShowWindow(void* pHandle, ShowWindowActionType action) {

    }

    void OpenFile(const SR_UTILS_NS::Path& path) {
        String command;

        if (path.IsAbs()) {
            command = path.ToStringRef();
        } else {
            command = "./" + path.ToStringRef();
        }

        std::system(command.c_str());
    }

    void WriteConsoleLog(StringView msg) {
        std::lock_guard lock(g_platformLogMutex);
        std::cout << msg.c_str() << std::flush;
    }

    void WriteConsoleError(StringView msg) {
        std::lock_guard lock(g_platformLogMutex);
        std::cerr << msg.c_str() << std::flush;
    }

    void WriteConsoleWarn(StringView msg) {
        std::lock_guard lock(g_platformLogMutex);
        std::cerr << msg.c_str() << std::flush;
    }

    void TextToClipboard(const String& text) { SRHaltOnce("Not implemented!"); }

    void CopyFilesToClipboard(std::list<SR_UTILS_NS::Path> paths) { SRHaltOnce("Not implemented!"); }

    void SetCurrentProcessDirectory(const SR_UTILS_NS::Path& directory) { SRHaltOnce("Not implemented!"); }

    void PasteFilesFromClipboard(const SR_UTILS_NS::Path& topath) { SRHaltOnce("Not implemented!"); }

    String GetClipboardText() {
        SRHaltOnce("Not implemented!");
        return String();
    }

    void DeInitializePlatform() {

    }

    void InitializePlatform() {
        SR_PLATFORM_NS::WriteConsoleLog("Platform::InitializePlatform() : initializing Linux platform...\n");
    }

    void ClearClipboard() { SRHaltOnce("Not implemented!"); }

    MouseState GetMouseState() {
        if (auto&& overridden = GetOverriddenMouseState()) {
            return overridden.value();
        }

        if (!gLinuxPlatformDisplayPtr) {
            gLinuxPlatformDisplayPtr = XOpenDisplay(nullptr);
        }

        if (!gLinuxPlatformDisplayPtr) {
            SR_ERROR("Platform::GetMousePos() : failed to open display.");
            return {};
        }

        Window root = DefaultRootWindow(gLinuxPlatformDisplayPtr);
        Window root_return, child_return;
        int root_x_return, root_y_return, win_x_return, win_y_return;
        unsigned int mask_return;

        XQueryPointer(
            gLinuxPlatformDisplayPtr, root, &root_return, &child_return, &root_x_return, &root_y_return, &win_x_return,
            &win_y_return, &mask_return
        );

        MouseState mouseState;
        mouseState.position = {static_cast<float>(root_x_return), static_cast<float>(root_y_return)};

        mouseState.buttonStates[0] = mask_return & Button1Mask;
        mouseState.buttonStates[1] = mask_return & Button3Mask;
        mouseState.buttonStates[2] = mask_return & Button2Mask;
        mouseState.buttonStates[3] = mask_return & Button4Mask;
        mouseState.buttonStates[4] = mask_return & Button5Mask;

        return mouseState;
    }

    SR_MATH_NS::FVector2 GetMousePos() { return GetMouseState().position; }

    KeyboardState GetSystemKeyboardState() {
        if (auto&& state = GetOverriddenKeyboardState()) {
            return state.value();
        }

        if (!gLinuxPlatformDisplayPtr) {
            gLinuxPlatformDisplayPtr = XOpenDisplay(nullptr);
        }

        if (!gLinuxPlatformDisplayPtr) {
            SR_ERROR("Platform::GetMousePos() : failed to open display.");
            return KeyboardState();
        }

        KeyboardState keyboardState;

        char keys_return[32];
        XQueryKeymap(gLinuxPlatformDisplayPtr, keys_return);

        for (int i = 0; i < 32; i++) {
            for (int j = 0; j < 8; j++) {
                if (keys_return[i] & (1 << j)) {
                    int keycode = i * 8 + j;
                    KeySym keysym = XKeycodeToKeysym(gLinuxPlatformDisplayPtr, keycode, 0);

                    auto it = keysymToIndex.find(keysym);
                    if (it != keysymToIndex.end()) {
                        if (keyboardState.keyStates[it->second] == 0) {        // Is State::Dowm?
                            keyboardState.keyStates[it->second] = 1;           // Then set State::Pressed
                        } else if (keyboardState.keyStates[it->second] == 1) { // Is State::UnPressed?
                            keyboardState.keyStates[it->second] = 2;           // Then set State::Down
                        }
                    }
                }
            }
        }

        return keyboardState;
    }

    void Sleep(uint64_t milliseconds) { std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds)); }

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
                result = static_cast<uint64_t>(atoll(line + vmRssKey.size())) * 1024;
                break;
            }
        }

        fclose(pStatusFile);

        return result;
    }

    void SetThreadPriority(void* nativeHandle, ThreadPriority priority) { SRHaltOnce("Not implemented!"); }

    void Terminate(bool isError) {
        if (isError) {
            SR_PLATFORM_NS::WriteConsoleError(
                "Function \"Terminate\" has been called... >_<\n" + SR_UTILS_NS::GetStacktrace()
            );
            SR_UTILS_NS::Breakpoint();
            std::terminate();
        } else {
            SR_PLATFORM_NS::WriteConsoleLog(
                "Function \"Terminate\" has been called...\n" + SR_UTILS_NS::GetStacktrace()
            );
            std::exit(0);
        }
    }

    void OpenWithAssociatedApp(const Path& filepath) { SRHaltOnce("Not implemented!"); }

    static void BuildArgv(const String& command, Vector<String>& args, Vector<char*>& argv) {
        String token;

        for (char symbol : command) {
            if (std::isspace(static_cast<unsigned char>(symbol))) {
                if (!token.empty()) {
                    args.emplace_back(std::move(token));
                    token = String();
                }
                continue;
            }

            token.push_back(symbol);
        }

        if (!token.empty()) {
            args.emplace_back(std::move(token));
        }

        argv.reserve(args.size() + 1);
        for (auto&& arg : args) {
            argv.push_back(arg.data());
        }
        argv.push_back(nullptr);
    }

    String ExecuteCommand(const String& command, const Vector<String>& env) {
        int pipefd[2];
        if (pipe(pipefd) == -1) {
            return "Error: pipe() failed: " + String(SR_UTILS_NS::GetErrorString(errno));
        }

        pid_t pid = fork();
        if (pid == -1) {
            return "Error: fork() failed: " + String(SR_UTILS_NS::GetErrorString(errno));
        }

        if (pid == 0) {
            // Дочерний процесс
            close(pipefd[0]); // Закрыть чтение

            dup2(pipefd[1], STDOUT_FILENO);
            dup2(pipefd[1], STDERR_FILENO);
            close(pipefd[1]);

            Vector<String> args;
            Vector<char*> argv;
            BuildArgv(command, args, argv);
            execvp(argv[0], argv.data());

            // Если execvp завершился, значит ошибка
            perror("execvp");
            _exit(127);
        }

        // Родительский процесс
        close(pipefd[1]); // Закрыть запись

        String result;
        char buffer[256];
        ssize_t count;
        while ((count = read(pipefd[0], buffer, sizeof(buffer))) > 0) {
            result.append(buffer, count);
        }
        close(pipefd[0]);

        int status = 0;
        waitpid(pid, &status, 0);
        if (!WIFEXITED(status)) {
            result += "Error: Process terminated abnormally\n";
        }

        return result;
    }

    Path GetApplicationPath() {
        char applicationPath[PATH_MAX] = { };
        if (!realpath("/proc/self/exe", applicationPath)) {
            return Path();
        }

        return Path(applicationPath);
    }

    Path GetApplicationDirectory() { return GetApplicationPath().GetFolder(); }

    std::optional<Path> GetApplicationCachePath() { return std::nullopt; }
    std::optional<Path> GetApplicationDataPath() { return std::nullopt; }

    std::optional<Path> GetApplicationLogPath() { return std::nullopt; }

    String GetApplicationName() {
        FILE* pCommFile = fopen("/proc/self/comm", "r");
        if (!pCommFile) {
            return String();
        }

        char name[256] = { };
        if (!fgets(name, sizeof(name), pCommFile)) {
            name[0] = '\0';
        }

        fclose(pCommFile);

        name[strcspn(name, " \t\r\n")] = '\0';

        return String(name);
    }

    bool FileIsHidden(const Path& path) { return path.GetBaseNameView()[0] == '.'; }

    void SelfOpen() {
        auto&& applicationPath = GetApplicationPath();

        pid_t pid;
        pid = fork();

        if (pid == 0) {
            execl(applicationPath.c_str(), nullptr);
        } else {
            SR_WARN("Platform::SelfOpen() : failed to create a new process.");
        }
    }

    bool IsAbsolutePath(const StringView path) {
        if (!path.empty() && path[0] == '/') {
            return true;
        }

        return false;
    }

    SR_MATH_NS::UVector2 GetScreenResolution() {
        SRHaltOnce("Not implemented!");
        return SR_MATH_NS::UVector2();
    }

    String GetSystemLanguage() {
        for (auto&& name : { "LC_ALL", "LC_MESSAGES", "LANG" }) {
            const char* value = std::getenv(name);
            if (value && std::strlen(value) >= 2 && value[0] != 'C') {
                return String(StringView(value, 2));
            }
        }
        return String();
    }

    double_t GetScreenDPI() {
        if (!gLinuxPlatformDisplayPtr) {
            gLinuxPlatformDisplayPtr = XOpenDisplay(nullptr);
        }

        auto&& screen = DefaultScreen(gLinuxPlatformDisplayPtr);

        // Get the screen width and height in pixels
        int screenWidth = DisplayWidth(gLinuxPlatformDisplayPtr, screen);
        int screenHeight = DisplayHeight(gLinuxPlatformDisplayPtr, screen);

        // Get the screen's physical dimensions (in millimeters)
        int screenWidthMM = DisplayWidthMM(gLinuxPlatformDisplayPtr, screen);
        int screenHeightMM = DisplayHeightMM(gLinuxPlatformDisplayPtr, screen);

        // Calculate DPI (dots per inch)
        double dpiX = screenWidth / (screenWidthMM / 25.4); // 25.4 mm in an inch
        double dpiY = screenHeight / (screenHeightMM / 25.4);

        // You can return either dpiX or dpiY (assuming they are close to each other)
        return (dpiX + dpiY) / 2;
    }

    Vector<SR_MATH_NS::UVector2> GetScreenResolutions() {
        Vector<SR_MATH_NS::UVector2> resolutions;
        if (auto&& pDisplay = XOpenDisplay(":0")) {
            XRRScreenResources* screen;
            XRRCrtcInfo* crtc_info;

            screen = XRRGetScreenResources(pDisplay, DefaultRootWindow(pDisplay));

            for (int32_t i = 0; i < ScreenCount(pDisplay); ++i) {
                crtc_info = XRRGetCrtcInfo(pDisplay, screen, screen->crtcs[i]);
                resolutions.emplace_back(crtc_info->width, crtc_info->height);
            }

            XCloseDisplay(pDisplay);
        }

        if (resolutions.empty()) {
            SR_LOG("Platform::GetScreenResolutions() : failed to get screen resolutions, returning default 400x400");
            resolutions.emplace_back(SR_MATH_NS::UVector2(800, 800));
        }

        return resolutions;
    }

    void SetEnvironmentVar(const std::string_view& name, const std::string_view& value) {
        setenv(name.data(), value.data(), 1);
    }

    static String GetLastErrorAsString() {
        if (errno == 0) {
            return String();
        }

        // Shall we use thread-safe strerror_r() instead of strerror()?
        return SR_UTILS_NS::GetErrorString(errno);
    }

    bool DownloadFile(const String& url, const Path& outputPath) {
        SRHaltOnce("Not implemented!");
        return false;
    }

    PlatformType GetType() { return PlatformType::Linux; }

    void* LoadLibraryModule(const Path& path) {
        void* pLibrary = dlopen(path.c_str(), RTLD_LAZY);
        if (!pLibrary) {
            SR_ERROR(
                "PlatformLinux::LoadLibraryModule() : failed to load library: {}\n\tError: {}", path,
                static_cast<const char*>(dlerror())
            );
            return nullptr;
        }

        return pLibrary;
    }

    bool UnloadLibraryModule(void* pLibrary) {
        if (!pLibrary) {
            SRHalt("PlatformLinux::UnloadLibraryModule() : library is nullptr!");
            return false;
        }

        if (dlclose(pLibrary) != 0) {
            auto&& errorMessage = dlerror();
            if (errorMessage) {
                SR_ERROR(
                    "PlatformLinux::UnloadLibraryModule() : failed to unload library!\n\tError: {}",
                    static_cast<const char*>(errorMessage)
                );
                return false;
            }

            SR_ERROR(
                "PlatformLinux::UnloadLibraryModule() : failed to unload library, but the OS didn't return any errors!"
            );
            return false;
        }

        return true;
    }

    void* GetLibraryFunctionAddress(void* pLibrary, const char* pFunctionName) {
        if (!pLibrary) {
            SRHalt("PlatformLinux::GetLibraryFunctionAddress() : library is nullptr!");
            return nullptr;
        }

        void* pFunction = dlsym(pLibrary, pFunctionName);
        if (!pFunction) {
            SR_ERROR("PlatformLinux::GetLibraryFunctionAddress() : failed to get function address: {}", pFunctionName);
            return nullptr;
        }

        return pFunction;
    }

    bool IsLibraryModuleLoaded(const Path& path) {
        if (void* h = dlopen(path.c_str(), RTLD_NOW | RTLD_NOLOAD)) {
            dlclose(h); // уменьшает refcount для NOLOAD
            return true;
        }
        return false;
    }
} // namespace SR_PLATFORM_NS
