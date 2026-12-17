//
// Created by innerviewer on 05.11.2023.
//

#include <Utils/Platform/Platform.h>
#include <Utils/Common/Breakpoint.h>
#include <Utils/Common/StringFormat.h>
#include <Utils/Debug.h>
#include <Utils/FileSystem/FileSystem.h>
#include <Utils/Network/Download.h>
#include <Utils/Platform/Process.h>
#include <Utils/Platform/Stacktrace.h>
#include <Utils/Types/RawPointerHolder.h>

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
#include <pthread.h>
#include <spawn.h>
#include <termios.h>
#include <unistd.h>

#ifdef SR_COMMON_USE_NATIVE_WAYLAND
    #include <wayland-client.h>
#endif

#include <Utils/Platform/XKeySymToKeyCode.h>

#include <sys/sendfile.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <sys/wait.h>

#include <climits>

namespace SR_PLATFORM_NS {
    static Display* gLinuxPlatformDisplayPtr = nullptr;

    static std::mutex g_mouseDeltaMutex;
    static SR_MATH_NS::FVector2 g_accumulatedMouseDelta = {};
    static std::atomic<bool> g_waylandCursorLockActive = false;

    static std::mutex g_waylandCallbacksMutex;
    static WaylandPlatformCallbacks g_waylandPlatformCallbacks;

    void SetWaylandPlatformCallbacks(const WaylandPlatformCallbacks& callbacks) {
        std::lock_guard lock(g_waylandCallbacksMutex);
        g_waylandPlatformCallbacks = callbacks;
    }

    void ResetWaylandPlatformCallbacks(const void* pUserData) {
        std::lock_guard lock(g_waylandCallbacksMutex);
        if (g_waylandPlatformCallbacks.pUserData == pUserData) {
            g_waylandPlatformCallbacks = {};
        }
    }

    static WaylandPlatformCallbacks GetWaylandPlatformCallbacks() {
        std::lock_guard lock(g_waylandCallbacksMutex);
        return g_waylandPlatformCallbacks;
    }

#ifdef SR_COMMON_USE_NATIVE_WAYLAND
    namespace Details {
        struct OutputInfo {
            wl_output* pOutput = nullptr;
            SR_MATH_NS::UVector2 resolution;
            int32_t physicalWidth = 0;
            int32_t physicalHeight = 0;
        };

        struct DisplayInfo {
            Vector<RawPointerHolder<OutputInfo>> outputs;
        };

        void OutputGeometry(
            void* pData, wl_output*, int32_t, int32_t, int32_t physicalWidth, int32_t physicalHeight, int32_t,
            const char*, const char*, int32_t
        ) {
            auto&& pOutput = static_cast<OutputInfo*>(pData);
            pOutput->physicalWidth = physicalWidth;
            pOutput->physicalHeight = physicalHeight;
        }

        void OutputMode(void* pData, wl_output*, uint32_t flags, int32_t width, int32_t height, int32_t) {
            if ((flags & WL_OUTPUT_MODE_CURRENT) && width > 0 && height > 0) {
                static_cast<OutputInfo*>(pData)->resolution = {static_cast<uint32_t>(width), static_cast<uint32_t>(height)};
            }
        }

        void OutputDone(void*, wl_output*) { }
        void OutputScale(void*, wl_output*, int32_t) { }

        static const wl_output_listener outputListener = {
            .geometry = OutputGeometry,
            .mode = OutputMode,
            .done = OutputDone,
            .scale = OutputScale
        };

        void RegistryGlobal(void* pData, wl_registry* pRegistry, uint32_t name, const char* pInterface, uint32_t version) {
            if (strcmp(pInterface, wl_output_interface.name) != 0) {
                return;
            }

            auto&& pDisplayInfo = static_cast<DisplayInfo*>(pData);
            auto&& output = pDisplayInfo->outputs.emplace_back(new OutputInfo());
            const uint32_t outputVersion = version < 2 ? version : 2;
            output->pOutput = static_cast<wl_output*>(wl_registry_bind(pRegistry, name, &wl_output_interface, outputVersion));
            wl_output_add_listener(output->pOutput, &outputListener, output.Get());
        }

        void RegistryGlobalRemove(void*, wl_registry*, uint32_t) { }

        static const wl_registry_listener registryListener = {
            .global = RegistryGlobal,
            .global_remove = RegistryGlobalRemove
        };

        bool QueryOutputs(DisplayInfo& displayInfo) {
            wl_display* pDisplay = wl_display_connect(nullptr);
            if (!pDisplay) {
                return false;
            }

            wl_registry* pRegistry = wl_display_get_registry(pDisplay);
            if (!pRegistry) {
                wl_display_disconnect(pDisplay);
                return false;
            }

            wl_registry_add_listener(pRegistry, &registryListener, &displayInfo);
            const bool success = wl_display_roundtrip(pDisplay) >= 0 && wl_display_roundtrip(pDisplay) >= 0;

            for (auto&& output : displayInfo.outputs) {
                if (output->pOutput) {
                    wl_output_destroy(output->pOutput);
                }
            }
            wl_registry_destroy(pRegistry);
            wl_display_disconnect(pDisplay);

            return success;
        }

        SR_MATH_NS::UVector2 GetBestResolution(const DisplayInfo& displayInfo) {
            SR_MATH_NS::UVector2 best;
            uint64_t bestArea = 0;
            for (auto&& output : displayInfo.outputs) {
                const uint64_t area = static_cast<uint64_t>(output->resolution.x) * output->resolution.y;
                if (!output->resolution.HasZero() && area >= bestArea) {
                    bestArea = area;
                    best = output->resolution;
                }
            }
            return best;
        }

        double_t GetDPI(const DisplayInfo& displayInfo) {
            for (auto&& output : displayInfo.outputs) {
                if (output->physicalWidth <= 0 || output->physicalHeight <= 0 || output->resolution.HasZero()) {
                    continue;
                }
                const double_t dpiX = output->resolution.x * 25.4 / output->physicalWidth;
                const double_t dpiY = output->resolution.y * 25.4 / output->physicalHeight;
                return (dpiX + dpiY) / 2.0;
            }
            return 96.0;
        }
    }
#endif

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
        return true;
    }

    void SetCursorVisible(bool isVisible) {
        if (GetWindowProtocolType() == WindowProtocolType::Wayland) {
            auto&& callbacks = GetWaylandPlatformCallbacks();
            if (callbacks.SetCursorVisible) {
                callbacks.SetCursorVisible(callbacks.pUserData, isVisible);
            }
            return;
        }

        if (!gLinuxPlatformDisplayPtr) {
            gLinuxPlatformDisplayPtr = XOpenDisplay(nullptr);
        }

        if (!gLinuxPlatformDisplayPtr) {
            SR_ERROR("Platform::SetCursorVisible() : failed to open display.");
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
        /// Linux crash dumps are routed by the system core dump configuration.
        (void)directory;
    }

    WindowProtocolType GetWindowProtocolType() {
    #ifdef SR_COMMON_USE_NATIVE_WAYLAND
        if (const char* pWaylandDisplay = std::getenv("WAYLAND_DISPLAY"); pWaylandDisplay && pWaylandDisplay[0] != '\0') {
            return WindowProtocolType::Wayland;
        }
    #endif
        if (const char* pDisplay = std::getenv("DISPLAY"); pDisplay && pDisplay[0] != '\0') {
            return WindowProtocolType::X11;
        }
        if (const char* pMirSocket = std::getenv("MIR_SOCKET"); pMirSocket && pMirSocket[0] != '\0') {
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
        return nullptr;
    }

    void SetInstance(void* pInstance) { (void)pInstance; }

    void SetMousePos(const SR_MATH_NS::IVector2& pos) {
        if (GetWindowProtocolType() == WindowProtocolType::Wayland) {
            return;
        }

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
        if (GetWindowProtocolType() == WindowProtocolType::Wayland) {
            return;
        }

        if (!gLinuxPlatformDisplayPtr) {
            gLinuxPlatformDisplayPtr = XOpenDisplay(nullptr);
        }

        if (!gLinuxPlatformDisplayPtr) {
            SR_ERROR("Platform::ConfineCursor() : failed to open display.");
            return;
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
        if (GetWindowProtocolType() == WindowProtocolType::Wayland) {
            return;
        }

        if (!gLinuxPlatformDisplayPtr) {
            gLinuxPlatformDisplayPtr = XOpenDisplay(nullptr);
        }

        if (!gLinuxPlatformDisplayPtr) {
            return;
        }

        XUngrabPointer(gLinuxPlatformDisplayPtr, CurrentTime);
    }

    void ShowWindow(void* pHandle, ShowWindowActionType action) {
        if (GetWindowProtocolType() == WindowProtocolType::Wayland) {
            auto&& callbacks = GetWaylandPlatformCallbacks();
            if (callbacks.ShowWindow) {
                callbacks.ShowWindow(callbacks.pUserData, pHandle, action);
            }
        }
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

    void TextToClipboard(const String& text) {
        auto&& callbacks = GetWaylandPlatformCallbacks();
        if (callbacks.TextToClipboard) {
            callbacks.TextToClipboard(callbacks.pUserData, text);
        }
    }

    void CopyFilesToClipboard(const Vector<SR_UTILS_NS::Path>& paths) {
        auto&& callbacks = GetWaylandPlatformCallbacks();
        if (callbacks.CopyFilesToClipboard) {
            callbacks.CopyFilesToClipboard(callbacks.pUserData, paths);
        }
    }

    void SetCurrentProcessDirectory(const SR_UTILS_NS::Path& directory) {
        if (chdir(directory.c_str()) != 0) {
            SR_ERROR(
                "Platform::SetCurrentProcessDirectory() : failed to change directory! Path: {}\n\tError: {}",
                directory, SR_UTILS_NS::GetErrorString(errno)
            );
        }
    }

    void PasteFilesFromClipboard(const SR_UTILS_NS::Path& topath) {
        auto&& callbacks = GetWaylandPlatformCallbacks();
        if (callbacks.PasteFilesFromClipboard) {
            callbacks.PasteFilesFromClipboard(callbacks.pUserData, topath);
        }
    }

    String GetClipboardText() {
        auto&& callbacks = GetWaylandPlatformCallbacks();
        if (callbacks.GetClipboardText) {
            return callbacks.GetClipboardText(callbacks.pUserData);
        }
        return String();
    }

    void DeInitializePlatform() {
        {
            std::lock_guard lock(g_waylandCallbacksMutex);
            g_waylandPlatformCallbacks = {};
        }
        SetOverriddenMouseState({});
        SetOverriddenKeyboardState({});
        SetCursorLockActive(false);

        {
            std::lock_guard lock(g_mouseDeltaMutex);
            g_accumulatedMouseDelta = {};
        }

        if (gLinuxPlatformDisplayPtr) {
            XCloseDisplay(gLinuxPlatformDisplayPtr);
            gLinuxPlatformDisplayPtr = nullptr;
        }
    }

    void InitializePlatform() {
        SR_PLATFORM_NS::WriteConsoleLog("Platform::InitializePlatform() : initializing Linux platform...\n");
    }

    void ClearClipboard() {
        auto&& callbacks = GetWaylandPlatformCallbacks();
        if (callbacks.ClearClipboard) {
            callbacks.ClearClipboard(callbacks.pUserData);
        }
    }

    MouseState GetMouseState() {
        if (auto&& overridden = GetOverriddenMouseState()) {
            return overridden.value();
        }

        if (GetWindowProtocolType() == WindowProtocolType::Wayland) {
            return {};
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

        if (GetWindowProtocolType() == WindowProtocolType::Wayland) {
            return {};
        }

        if (!gLinuxPlatformDisplayPtr) {
            gLinuxPlatformDisplayPtr = XOpenDisplay(nullptr);
        }

        if (!gLinuxPlatformDisplayPtr) {
            SR_ERROR("Platform::GetSystemKeyboardState() : failed to open display.");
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

    void SetThreadPriority(void* nativeHandle, ThreadPriority priority) {
        if (!nativeHandle) {
            return;
        }

        int32_t niceValue = 0;
        switch (priority) {
            case ThreadPriority::SR_THREAD_PRIORITY_ABOVE_NORMAL: niceValue = -5; break;
            case ThreadPriority::SR_THREAD_PRIORITY_BELOW_NORMAL: niceValue = 5; break;
            case ThreadPriority::SR_THREAD_PRIORITY_HIGHEST: niceValue = -10; break;
            case ThreadPriority::SR_THREAD_PRIORITY_IDLE: niceValue = 19; break;
            case ThreadPriority::SR_THREAD_PRIORITY_LOWEST: niceValue = 10; break;
            case ThreadPriority::SR_THREAD_PRIORITY_NORMAL: niceValue = 0; break;
            case ThreadPriority::SR_THREAD_PRIORITY_TIME_CRITICAL: niceValue = -20; break;
            default:
                SR_WARN("Platform::SetThreadPriority() : unknown priority!");
                return;
        }

        const pthread_t thread = reinterpret_cast<pthread_t>(nativeHandle);
        pid_t threadId = -1;

    #if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 34))
        threadId = pthread_gettid_np(thread);
    #else
        if (pthread_equal(thread, pthread_self())) {
            threadId = static_cast<pid_t>(syscall(SYS_gettid));
        }
        else {
            SR_WARN("Platform::SetThreadPriority() : setting another thread's priority requires glibc 2.34 or newer!");
            return;
        }
    #endif

        if (setpriority(PRIO_PROCESS, static_cast<id_t>(threadId), niceValue) != 0) {
            SR_ERROR("Platform::SetThreadPriority() : failed to set priority! Error: {}", SR_UTILS_NS::GetErrorString(errno));
        }
    }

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

    void OpenWithAssociatedApp(const Path& filepath) {
        if (!OpenAssociated(filepath.ToStringView())) {
            SR_ERROR("Platform::OpenWithAssociatedApp() : failed to open path: {}", filepath);
        }
    }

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

    static Optional<Path> GetXdgApplicationPath(const char* pVariable, StringView fallback) {
        Path root;
        if (const char* pDirectory = getenv(pVariable); pDirectory && pDirectory[0] == '/') {
            root = Path(pDirectory);
        }
        else if (const char* pHome = getenv("HOME"); pHome && pHome[0] == '/') {
            root = Path(pHome).Concat(fallback);
        }

        if (root.empty()) {
            return {};
        }

        auto&& info = GetApplicationInfo();
        return root.Concat(info.organization).Concat(info.name);
    }

    Optional<Path> GetApplicationCachePath() {
        return GetXdgApplicationPath("XDG_CACHE_HOME", ".cache");
    }

    Optional<Path> GetApplicationDataPath() {
        return GetXdgApplicationPath("XDG_DATA_HOME", ".local/share");
    }

    Optional<Path> GetApplicationLogPath() {
        auto&& path = GetXdgApplicationPath("XDG_STATE_HOME", ".local/state");
        if (!path) {
            return {};
        }
        return path->Concat("Logs");
    }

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

    bool FileIsHidden(const Path& path) {
        const auto baseName = path.GetBaseNameView();
        return !baseName.empty() && baseName[0] == '.';
    }

    void SelfOpen() {
        auto&& applicationPath = GetApplicationPath();
        const pid_t pid = fork();

        if (pid < 0) {
            SR_ERROR("Platform::SelfOpen() : failed to create a new process. Error: {}", SR_UTILS_NS::GetErrorString(errno));
            return;
        }

        if (pid == 0) {
            execl(applicationPath.c_str(), applicationPath.c_str(), nullptr);
            _exit(127);
        }
    }

    bool IsAbsolutePath(const StringView path) {
        if (!path.empty() && path[0] == '/') {
            return true;
        }

        return false;
    }

    SR_MATH_NS::UVector2 GetScreenResolution() {
        if (GetWindowProtocolType() == WindowProtocolType::Wayland) {
            auto&& callbacks = GetWaylandPlatformCallbacks();
            if (callbacks.GetScreenResolution) {
                const auto resolution = callbacks.GetScreenResolution(callbacks.pUserData);
                if (!resolution.HasZero()) {
                    return resolution;
                }
            }

        #ifdef SR_COMMON_USE_NATIVE_WAYLAND
            Details::DisplayInfo displayInfo;
            if (Details::QueryOutputs(displayInfo)) {
                return Details::GetBestResolution(displayInfo);
            }
        #endif
            return {};
        }

        if (!gLinuxPlatformDisplayPtr) {
            gLinuxPlatformDisplayPtr = XOpenDisplay(nullptr);
        }
        if (!gLinuxPlatformDisplayPtr) {
            return {};
        }

        const int32_t screen = DefaultScreen(gLinuxPlatformDisplayPtr);
        return {
            static_cast<uint32_t>(DisplayWidth(gLinuxPlatformDisplayPtr, screen)),
            static_cast<uint32_t>(DisplayHeight(gLinuxPlatformDisplayPtr, screen))
        };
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
        if (GetWindowProtocolType() == WindowProtocolType::Wayland) {
            auto&& callbacks = GetWaylandPlatformCallbacks();
            if (callbacks.GetScreenDPI) {
                return callbacks.GetScreenDPI(callbacks.pUserData);
            }

        #ifdef SR_COMMON_USE_NATIVE_WAYLAND
            Details::DisplayInfo displayInfo;
            if (Details::QueryOutputs(displayInfo)) {
                return Details::GetDPI(displayInfo);
            }
        #endif
            return 96.0;
        }

        if (!gLinuxPlatformDisplayPtr) {
            gLinuxPlatformDisplayPtr = XOpenDisplay(nullptr);
        }
        if (!gLinuxPlatformDisplayPtr) {
            return 96.0;
        }

        auto&& screen = DefaultScreen(gLinuxPlatformDisplayPtr);

        const int32_t screenWidth = DisplayWidth(gLinuxPlatformDisplayPtr, screen);
        const int32_t screenHeight = DisplayHeight(gLinuxPlatformDisplayPtr, screen);
        const int32_t screenWidthMM = DisplayWidthMM(gLinuxPlatformDisplayPtr, screen);
        const int32_t screenHeightMM = DisplayHeightMM(gLinuxPlatformDisplayPtr, screen);
        if (screenWidthMM <= 0 || screenHeightMM <= 0) {
            return 96.0;
        }

        const double_t dpiX = screenWidth * 25.4 / screenWidthMM;
        const double_t dpiY = screenHeight * 25.4 / screenHeightMM;
        return (dpiX + dpiY) / 2.0;
    }

    Vector<SR_MATH_NS::UVector2> GetScreenResolutions() {
        if (GetWindowProtocolType() == WindowProtocolType::Wayland) {
            auto&& callbacks = GetWaylandPlatformCallbacks();
            if (callbacks.GetScreenResolutions) {
                auto resolutions = callbacks.GetScreenResolutions(callbacks.pUserData);
                if (!resolutions.empty()) {
                    return resolutions;
                }
            }

            Vector<SR_MATH_NS::UVector2> resolutions;
        #ifdef SR_COMMON_USE_NATIVE_WAYLAND
            Details::DisplayInfo displayInfo;
            if (Details::QueryOutputs(displayInfo)) {
                for (auto&& output : displayInfo.outputs) {
                    if (!output->resolution.HasZero()) {
                        resolutions.emplace_back(output->resolution);
                    }
                }
            }
        #endif
            return resolutions;
        }

        Vector<SR_MATH_NS::UVector2> resolutions;
        if (auto&& pDisplay = XOpenDisplay(nullptr)) {
            XRRScreenResources* pScreen = XRRGetScreenResources(pDisplay, DefaultRootWindow(pDisplay));
            if (pScreen) {
                for (int32_t i = 0; i < pScreen->ncrtc; ++i) {
                    XRRCrtcInfo* pCrtcInfo = XRRGetCrtcInfo(pDisplay, pScreen, pScreen->crtcs[i]);
                    if (!pCrtcInfo) {
                        continue;
                    }
                    if (pCrtcInfo->width > 0 && pCrtcInfo->height > 0) {
                        resolutions.emplace_back(pCrtcInfo->width, pCrtcInfo->height);
                    }
                    XRRFreeCrtcInfo(pCrtcInfo);
                }
                XRRFreeScreenResources(pScreen);
            }
            XCloseDisplay(pDisplay);
        }

        if (resolutions.empty()) {
            SR_LOG("Platform::GetScreenResolutions() : failed to get screen resolutions, returning default 800x800");
            resolutions.emplace_back(SR_MATH_NS::UVector2(800, 800));
        }

        return resolutions;
    }

    void SetEnvironmentVar(StringView name, StringView value) {
        const String nameString(name);
        const String valueString(value);
        if (setenv(nameString.c_str(), valueString.c_str(), 1) != 0) {
            SR_ERROR("Platform::SetEnvironmentVar() : failed to set variable! Error: {}", SR_UTILS_NS::GetErrorString(errno));
        }
    }

    static String GetLastErrorAsString() {
        if (errno == 0) {
            return String();
        }

        // Shall we use thread-safe strerror_r() instead of strerror()?
        return SR_UTILS_NS::GetErrorString(errno);
    }

    bool DownloadFile(const String& url, const Path& outputPath) {
        SR_NETWORK_NS::DownloadRequest request;
        request.url = url;
        request.destination = outputPath;
        return SR_NETWORK_NS::Download(request);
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
