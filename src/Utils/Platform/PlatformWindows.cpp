//
// Created by Monika on 17.03.2022.
//

#include <Utils/Platform/Platform.h>
#include <Utils/Platform/Stacktrace.h>
#include <Utils/FileSystem/FileSystem.h>
#include <Utils/Common/Breakpoint.h>
#include <Utils/Common/StringFormat.h>
#include <Utils/Debug.h>
#include <Utils/Common/StringAtomLiterals.h>
#include <Utils/Profile/TracyContext.h>
#include <Utils/Types/Vector.h>

#include <Windows.h>
#include <Psapi.h>
#include <rpc.h>
#include <tchar.h>
#include <shellapi.h>
#include <commdlg.h>
#include <shlobj.h>
#include <ImageHlp.h>
#include <csignal>
#include <cwchar>
#include <sddl.h>
#include <wininet.h>
#include <shobjidl.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <tlhelp32.h>

#include <filesystem>

#ifdef SR_MINGW
    #include <ShObjIdl.h>
#endif

#include <Utils/Platform/WindowsMemoryAllocationHooks.h>

#include "../Network/HTTP/WindowsHTTPClient.cpp"

namespace SR_UTILS_NS::Platform {
    bool OpenFileStream(std::fstream& stream, StringView path, std::ios::openmode mode) {
        const String physicalPath(path);
    #ifdef SR_MINGW
        stream.open(physicalPath.c_str(), mode);
    #else
        const int32_t size = MultiByteToWideChar(CP_UTF8, 0, physicalPath.c_str(), -1, nullptr, 0);
        if (size <= 0) {
            return false;
        }
        Vector<wchar_t> widePath(size);
        if (!MultiByteToWideChar(CP_UTF8, 0, physicalPath.c_str(), -1, widePath.data(), size)) {
            return false;
        }
        stream.open(widePath.data(), mode);
    #endif
        return stream.is_open();
    }

    Path::Type GetPathType(StringView path) {
        SR_TRACY_ZONE;

        if (path.size() < 2 || path[1] != ':') {
            return Path::Type::Undefined;
        }

        /// Кодировка узких путей - как у функций CRT, которыми открываются файлы: она зависит от локали
        const UINT codePage = ___lc_codepage_func() == CP_UTF8 ? CP_UTF8 : CP_ACP;

        std::array<wchar_t, 1024> widePath;
        if (!MultiByteToWideChar(codePage, 0, path.data(), -1, widePath.data(), static_cast<int32_t>(widePath.size()))) {
            return Path::Type::Undefined;
        }

        const DWORD attributes = GetFileAttributesW(widePath.data());
        if (attributes == INVALID_FILE_ATTRIBUTES) {
            return Path::Type::Undefined;
        }

        return (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0 ? Path::Type::Folder : Path::Type::File;
    }

    bool FlushFileToDisk(StringView path) {
        const String physicalPath(path);
        const int32_t size = MultiByteToWideChar(CP_UTF8, 0, physicalPath.c_str(), -1, nullptr, 0);
        if (size <= 0) {
            return false;
        }
        Vector<wchar_t> widePath(size);
        if (!MultiByteToWideChar(CP_UTF8, 0, physicalPath.c_str(), -1, widePath.data(), size)) {
            return false;
        }
        const HANDLE handle = CreateFileW(widePath.data(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle == INVALID_HANDLE_VALUE) {
            return false;
        }
        const bool result = FlushFileBuffers(handle) != 0;
        CloseHandle(handle);
        return result;
    }

    bool ReplaceFileAtomic(StringView source, StringView destination) {
        const String sourcePath(source);
        const String destinationPath(destination);
        const int32_t sourceSize = MultiByteToWideChar(CP_UTF8, 0, sourcePath.c_str(), -1, nullptr, 0);
        const int32_t destinationSize = MultiByteToWideChar(CP_UTF8, 0, destinationPath.c_str(), -1, nullptr, 0);
        if (sourceSize <= 0 || destinationSize <= 0) {
            return false;
        }
        Vector<wchar_t> wideSource(sourceSize);
        Vector<wchar_t> wideDestination(destinationSize);
        if (!MultiByteToWideChar(CP_UTF8, 0, sourcePath.c_str(), -1, wideSource.data(), sourceSize) ||
            !MultiByteToWideChar(CP_UTF8, 0, destinationPath.c_str(), -1, wideDestination.data(), destinationSize)) {
            return false;
        }
        return MoveFileExW(wideSource.data(), wideDestination.data(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    }

    bool RemoveFile(StringView path) {
        const String physicalPath(path);
        const int32_t size = MultiByteToWideChar(CP_UTF8, 0, physicalPath.c_str(), -1, nullptr, 0);
        if (size <= 0) {
            return false;
        }
        Vector<wchar_t> widePath(size);
        if (!MultiByteToWideChar(CP_UTF8, 0, physicalPath.c_str(), -1, widePath.data(), size)) {
            return false;
        }
        return DeleteFileW(widePath.data()) != 0;
    }

    /// GetTempPathW (TMP, TEMP, профиль пользователя) в UTF-8: путь может быть не в кодовой странице системы
    Path GetTempDirectory() {
        wchar_t buffer[MAX_PATH + 1] = {};
        const DWORD length = GetTempPathW(MAX_PATH + 1, buffer);
        if (length == 0 || length > MAX_PATH) {
            return Path("C:/Windows/Temp");
        }

        const int32_t size = WideCharToMultiByte(CP_UTF8, 0, buffer, static_cast<int32_t>(length), nullptr, 0, nullptr, nullptr);
        if (size <= 0) {
            return Path("C:/Windows/Temp");
        }

        Vector<char> utf8(static_cast<uint64_t>(size));
        if (!WideCharToMultiByte(CP_UTF8, 0, buffer, static_cast<int32_t>(length), utf8.data(), size, nullptr, nullptr)) {
            return Path("C:/Windows/Temp");
        }
        return Path(StringView(utf8.data(), utf8.size()));
    }

    String FormatLocalDateTime(const std::tm& calendar) {
        SYSTEMTIME local = {};
        local.wYear = static_cast<WORD>(calendar.tm_year + 1900);
        local.wMonth = static_cast<WORD>(calendar.tm_mon + 1);
        local.wDay = static_cast<WORD>(calendar.tm_mday);
        local.wHour = static_cast<WORD>(calendar.tm_hour);
        local.wMinute = static_cast<WORD>(calendar.tm_min);
        local.wSecond = static_cast<WORD>(calendar.tm_sec);
        wchar_t date[128] = {};
        wchar_t clock[128] = {};
        if (!GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &local, nullptr, date, 128, nullptr) ||
            !GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &local, nullptr, clock, 128)) {
            return String();
        }
        char dateUtf8[512] = {};
        char timeUtf8[512] = {};
        if (!WideCharToMultiByte(CP_UTF8, 0, date, -1, dateUtf8, 512, nullptr, nullptr) ||
            !WideCharToMultiByte(CP_UTF8, 0, clock, -1, timeUtf8, 512, nullptr, nullptr)) {
            return String();
        }
        return "{} {}"_format(dateUtf8, timeUtf8);
    }

    std::wstring ConvertToUnicode(const String& str) {
        UINT codePage = CP_ACP;
        DWORD flags = 0;
        int resultSize = MultiByteToWideChar
                (codePage     // CodePage
                        , flags        // dwFlags
                        , str.c_str()  // lpMultiByteStr
                        , str.length() // cbMultiByte
                        , NULL         // lpWideCharStr
                        , 0            // cchWideChar
                );
        Vector<wchar_t> result(static_cast<SizeType>(resultSize + 1), L'\0');
        MultiByteToWideChar
                (codePage     // CodePage
                        , flags        // dwFlags
                        , str.c_str()  // lpMultiByteStr
                        , str.length() // cbMultiByte
                        , &result[0]   // lpWideCharStr
                        , resultSize   // cchWideChar
                );
        return &result[0];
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
        std::cout << msg.c_str() << std::flush;
    }

    String GetLastErrorAsString()
    {
        //Get the error message ID, if any.
        DWORD errorMessageID = ::GetLastError();
        if(errorMessageID == 0) {
            return String(); //No error message has been recorded
        }
        LPSTR messageBuffer = nullptr;
        //Ask Win32 to give us the string version of that message ID.
        //The parameters we pass in, tell Win32 to create the buffer that holds the message for us (because we don't yet know how long the message string will be).
        size_t size = FormatMessageA(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                                     NULL, errorMessageID, MAKELANGID(LANG_ENGLISH, SUBLANG_DEFAULT), (LPSTR)&messageBuffer, 0, NULL);
        String message(StringView(messageBuffer, size - 3));
        //Free the Win32's string's buffer.
        LocalFree(messageBuffer);
        return message;
    }

    void PrintErrorMessage(HRESULT hr) {
        LPVOID msgBuffer;
        DWORD dw = FormatMessage(
            FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
            NULL, hr, MAKELANGID(LANG_ENGLISH, SUBLANG_DEFAULT), (LPSTR)&msgBuffer, 0, NULL
        );

        if (dw) {
            SR_ERROR("PlatformWindows::PrintErrorMessage() : {}", static_cast<const char*>(msgBuffer));
            LocalFree(msgBuffer);
        }
        else {
            SR_ERROR("PlatformWindows::PrintErrorMessage() : unknown error code: {}", hr);
        }
    }

    String ErrorCodeToString(const DWORD a_error_code)
    {
        // Get the last windows error message.
        char msg_buf[1025] = { 0 };
        // Get the error message for our os code.
        if (FormatMessage(FORMAT_MESSAGE_FROM_SYSTEM,
                          0,
                          a_error_code,
                          0,
                          msg_buf,
                          sizeof(msg_buf) - 1,
                          0))
        {
            // Remove trailing newline character.
            char* nl_ptr = 0;
            if (0 != (nl_ptr = strchr(msg_buf, '\n')))
            {
                *nl_ptr = '\0';
            }
            if (0 != (nl_ptr = strchr(msg_buf, '\r')))
            {
                *nl_ptr = '\0';
            }
            return String(msg_buf);
        }
        return String("Failed to get error message");
    }
}

namespace SR_UTILS_NS::Platform {
    void SegmentationHandler(int sig) {
        WriteConsoleError("Application crashed!\n" + SR_UTILS_NS::GetStacktrace());
        Breakpoint();
        exit(1);
    }

    void StdHandler() {
        SegmentationHandler(1);
    }

    uint32_t GetCurrentProcessId() {
        return static_cast<uint32_t>(::GetCurrentProcessId());
    }

    void InitSegmentationHandler() {
        signal(SIGSEGV, SegmentationHandler);
        std::set_terminate(StdHandler);
    }

    /// Путь готовится заранее: в обработчике падения куча может быть повреждена, строить строки там нельзя.
    static wchar_t g_crashDumpDirectory[MAX_PATH] = {};

    void SetCrashDumpDirectory(const SR_UTILS_NS::Path& directory) {
        String nativePath = directory.ToString();
        std::replace(nativePath.begin(), nativePath.end(), '/', '\\');
        if (!nativePath.empty() && nativePath.back() != '\\') {
            nativePath += '\\';
        }

        wchar_t widePath[MAX_PATH] = {};
        const int32_t size = MultiByteToWideChar(CP_UTF8, 0, nativePath.c_str(), -1, widePath, MAX_PATH);
        if (size <= 1) {
            SR_PLATFORM_NS::WriteConsoleError("Platform::SetCrashDumpDirectory() : invalid crash dump directory \"{}\"!\n"_format(nativePath));
            return;
        }

        std::memcpy(g_crashDumpDirectory, widePath, sizeof(widePath));
    }

    WindowProtocolType GetWindowProtocolType() {
        return WindowProtocolType::WinAPI;
    }

    LONG WINAPI SRCustomExceptionHandler(EXCEPTION_POINTERS* pExceptionInfo) {
        static volatile LONG handlingException = 0;
        if (InterlockedCompareExchange(&handlingException, 1, 0) != 0) {
            return EXCEPTION_EXECUTE_HANDLER;
        }

        char buffer[1024];
        char crashLog[2048] = {};
        int32_t crashLogSize = 0;
        auto&& AppendCrashLog = [&crashLog, &crashLogSize](const char* text) {
            const int32_t written = std::snprintf(crashLog + crashLogSize, sizeof(crashLog) - crashLogSize, "%s", text);
            if (written <= 0) {
                return;
            }

            crashLogSize += written;
            if (crashLogSize >= static_cast<int32_t>(sizeof(crashLog))) {
                crashLogSize = static_cast<int32_t>(sizeof(crashLog)) - 1;
            }
        };

        auto&& pRecord = pExceptionInfo->ExceptionRecord;
        std::snprintf(buffer, sizeof(buffer), "SRCustomExceptionHandler() : SEH exception: code = 0x%08lX, instruction = %p, thread = %lu\n",
            pRecord->ExceptionCode, pRecord->ExceptionAddress, ::GetCurrentThreadId());
        SR_PLATFORM_NS::WriteConsoleError(buffer);
        AppendCrashLog(buffer);

        if (pRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && pRecord->NumberParameters >= 2) {
            std::snprintf(buffer, sizeof(buffer), "SRCustomExceptionHandler() : access violation: operation = %llu (0=read, 1=write, 8=execute), address = %p\n",
                static_cast<uint64_t>(pRecord->ExceptionInformation[0]), reinterpret_cast<void*>(pRecord->ExceptionInformation[1]));
            SR_PLATFORM_NS::WriteConsoleError(buffer);
            AppendCrashLog(buffer);
        }

        HMODULE pModule = nullptr;
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCSTR>(pRecord->ExceptionAddress), &pModule))
        {
            char modulePath[MAX_PATH] = {};
            GetModuleFileNameA(pModule, modulePath, MAX_PATH);
            std::snprintf(buffer, sizeof(buffer), "SRCustomExceptionHandler() : module = %s, offset = 0x%llX\n", modulePath,
                static_cast<uint64_t>(reinterpret_cast<uintptr_t>(pRecord->ExceptionAddress) - reinterpret_cast<uintptr_t>(pModule)));
            SR_PLATFORM_NS::WriteConsoleError(buffer);
            AppendCrashLog(buffer);
        }

        wchar_t dumpDirectory[MAX_PATH] = {};
        if (g_crashDumpDirectory[0] != L'\0') {
            std::memcpy(dumpDirectory, g_crashDumpDirectory, sizeof(dumpDirectory));
        }
        else {
            const DWORD pathLength = GetTempPathW(MAX_PATH, dumpDirectory);
            if (pathLength == 0 || pathLength >= MAX_PATH) {
                dumpDirectory[0] = L'\0';
            }
        }

        wchar_t dumpPath[MAX_PATH] = {};
        const int32_t written = dumpDirectory[0] != L'\0'
            ? std::swprintf(dumpPath, MAX_PATH, L"%lsSREngine-crash-%lu.dmp", dumpDirectory, ::GetCurrentProcessId())
            : -1;

        HANDLE pFile = written > 0 && written < MAX_PATH
            ? CreateFileW(dumpPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr)
            : INVALID_HANDLE_VALUE;

        if (pFile == INVALID_HANDLE_VALUE) {
            std::snprintf(buffer, sizeof(buffer), "SRCustomExceptionHandler() : failed to create crash dump, Windows error = %lu\n", ::GetLastError());
            SR_PLATFORM_NS::WriteConsoleError(buffer);
            AppendCrashLog(buffer);
        }
        else {
            MINIDUMP_EXCEPTION_INFORMATION exceptionInfo = {};
            exceptionInfo.ThreadId = ::GetCurrentThreadId();
            exceptionInfo.ExceptionPointers = pExceptionInfo;
            exceptionInfo.ClientPointers = FALSE;
            const BOOL saved = MiniDumpWriteDump(::GetCurrentProcess(), ::GetCurrentProcessId(), pFile,
                static_cast<MINIDUMP_TYPE>(MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules),
                &exceptionInfo, nullptr, nullptr);
            const DWORD dumpError = saved ? ERROR_SUCCESS : ::GetLastError();
            CloseHandle(pFile);

            std::snprintf(buffer, sizeof(buffer), "SRCustomExceptionHandler() : crash dump %s, path = %ls, Windows error = %lu\n",
                saved ? "saved" : "failed", dumpPath, dumpError);
            SR_PLATFORM_NS::WriteConsoleError(buffer);
            AppendCrashLog(buffer);
        }

        /// Лог сбрасывается после дампа: на повреждённой куче запись в файл может упасть повторно, а дамп важнее.
        SR_UTILS_NS::Debug::Instance().FlushOnCrash(crashLog);

        return EXCEPTION_EXECUTE_HANDLER;
    }

    /// Повреждение кучи ntdll обрабатывает как fail-fast: до SetUnhandledExceptionFilter оно не доходит,
    /// но vectored-обработчики вызываются до завершения процесса.
    LONG WINAPI SRHeapCorruptionHandler(EXCEPTION_POINTERS* pExceptionInfo) {
        constexpr DWORD heapCorruptionCode = 0xC0000374;
        if (pExceptionInfo->ExceptionRecord->ExceptionCode == heapCorruptionCode) {
            SRCustomExceptionHandler(pExceptionInfo);
        }
        return EXCEPTION_CONTINUE_SEARCH;
    }

    void SetRegistryValue(HKEY root, const char* subKey, const char* value) {
        HKEY hKey;
        LSTATUS status = RegCreateKeyExA(root, subKey, 0, NULL, 0, KEY_WRITE, NULL, &hKey, NULL);
        if (status != ERROR_SUCCESS) {
            SR_PLATFORM_NS::WriteConsoleError("SetRegistryValue() : failed to create/open registry key {}! Error: {}"_format(subKey));
            return;
        }
        status = RegSetValueExA(hKey, NULL, 0, REG_SZ, (const BYTE*)value, (DWORD)strlen(value) + 1);
        if (status != ERROR_SUCCESS) {
            SR_PLATFORM_NS::WriteConsoleError("SetRegistryValue() : failed to set registry value for key {}! Error: {}"_format(subKey));
        }
        RegCloseKey(hKey);
    }

    void DeInitializePlatform() {
        DeInitMemoryHooks();
    }

    void RegisterApplication() {
        SR_TRACY_ZONE;
        SR_LOG("Platform::RegisterApplication() : register application...\n");

        /// Регистрация расширения .srproject для открытия проектов в редакторе
        {
            String executablePath = GetApplicationPath().ToString();
            std::replace(executablePath.begin(), executablePath.end(), '/', '\\');
            String appPath = "\"{}\" \"%1\""_format(executablePath);

            // .srproject → SRProjectFile
            SetRegistryValue(HKEY_CURRENT_USER, "Software\\Classes\\.srproject", "SRProjectFile");
            // описание
            SetRegistryValue(HKEY_CURRENT_USER, "SRProjectFile", "SpaRcle Project File");
            // команда запуска
            SetRegistryValue(HKEY_CURRENT_USER, "Software\\Classes\\SRProjectFile\\shell\\open\\command", appPath.c_str());

            /// Уведомляем систему об изменении ассоциаций файлов, чтобы изменения вступили в силу
            SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
        }
    }

    void InitializePlatform() {
        SR_TRACY_ZONE;
        SR_PLATFORM_NS::WriteConsoleLog("Platform::InitializePlatform() : initializing Windows platform...\n");

        InitMemoryHooks();

        SetUnhandledExceptionFilter(SRCustomExceptionHandler);
        AddVectoredExceptionHandler(1, SRHeapCorruptionHandler);
        SetPriorityClass(GetCurrentProcess(), REALTIME_PRIORITY_CLASS);

        /// Должно быть до создания первого окна процесса, иначе Windows растягивает окна как DPI-unaware.
        /// Функция и DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 (-4) недоступны в заголовках при версии Windows этого модуля.
        if (const HMODULE hUser32 = GetModuleHandleW(L"user32.dll")) {
            auto&& pSetDpiAwarenessContext = reinterpret_cast<BOOL(WINAPI*)(HANDLE)>(GetProcAddress(hUser32, "SetProcessDpiAwarenessContext"));
            if (pSetDpiAwarenessContext && !pSetDpiAwarenessContext(reinterpret_cast<HANDLE>(-4)) && GetLastError() != ERROR_ACCESS_DENIED) {
                SR_PLATFORM_NS::WriteConsoleLog("Platform::InitializePlatform() : failed to set DPI awareness, error: {}\n"_format(GetLastError()));
            }
        }

        HKEY hKey = nullptr;
        constexpr const wchar_t* subKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\ComDlg32\\LastVisitedPidlMRU";
        const LSTATUS openResult = RegOpenKeyExW(HKEY_CURRENT_USER, subKey, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &hKey);
        if (openResult != ERROR_SUCCESS) {
            if (openResult != ERROR_FILE_NOT_FOUND && openResult != ERROR_PATH_NOT_FOUND) {
                SR_PLATFORM_NS::WriteConsoleLog("InitializePlatform() : skipping recent folder cleanup, registry error: {}\n"_format(openResult));
            }
            return;
        }

        const auto appName = SR_PLATFORM_NS::GetApplicationName();
        const int32_t wideNameSize = MultiByteToWideChar(CP_ACP, 0, appName.c_str(), -1, nullptr, 0);
        Vector<wchar_t> wideName;
        if (wideNameSize <= 1) {
            RegCloseKey(hKey);
            return;
        }
        wideName.resize(wideNameSize);
        if (MultiByteToWideChar(CP_ACP, 0, appName.c_str(), -1, wideName.data(), wideNameSize) != wideNameSize) {
            RegCloseKey(hKey);
            return;
        }
        const SizeType nameBytes = static_cast<SizeType>(wideNameSize - 1) * sizeof(wchar_t);

        for (DWORD index = 0; ; ++index) {
            std::array<wchar_t, 2048> valueName{};
            std::array<BYTE, 2048> data{};
            DWORD valueNameSize = static_cast<DWORD>(valueName.size());
            DWORD dataSize = static_cast<DWORD>(data.size());
            DWORD type = 0;
            const LSTATUS result = RegEnumValueW(hKey, index, valueName.data(), &valueNameSize, nullptr, &type, data.data(), &dataSize);
            if (result == ERROR_NO_MORE_ITEMS) {
                break;
            }
            if (result == ERROR_MORE_DATA) {
                continue;
            }
            if (result != ERROR_SUCCESS) {
                SR_PLATFORM_NS::WriteConsoleLog("InitializePlatform() : skipping recent folder cleanup, enumeration error: {}\n"_format(result));
                break;
            }

            if (type == REG_BINARY && dataSize >= nameBytes && memcmp(data.data(), wideName.data(), nameBytes) == 0) {
                const LSTATUS clearResult = RegSetValueExW(hKey, valueName.data(), 0, REG_BINARY, nullptr, 0);
                if (clearResult != ERROR_SUCCESS) {
                    SR_PLATFORM_NS::WriteConsoleLog("InitializePlatform() : skipping recent folder cleanup, write error: {}\n"_format(clearResult));
                }
                break;
            }
        }

        RegCloseKey(hKey);
    }

    void SetInstance(void*) {

    }

    void* GetInstance() {
        return nullptr;
    }

    void* LoadLibraryModule(const Path& path) {
        String winAPIPath = path.ToString();
        std::replace(winAPIPath.begin(), winAPIPath.end(), '/', '\\');

        void* pLibrary = LoadLibrary(winAPIPath.c_str());
        if (!pLibrary) {
            SR_ERROR("PlatformWindows::LoadLibraryModule() : failed to load library: {}\n\tError: {}", path, GetLastErrorAsString());
            return nullptr;
        }

        return pLibrary;
    }

    bool UnloadLibraryModule(void* pLibrary) {
        if (!pLibrary) {
            SRHalt("PlatformWindows::UnloadLibraryModule() : library is nullptr!");
            return false;
        }

        if (!FreeLibrary(static_cast<HMODULE>(pLibrary))) {
            SR_ERROR("PlatformWindows::UnloadLibraryModule() : failed to unload library: {}\n\tError: {}", GetLastErrorAsString());
            return false;
        }

        return true;
    }

    void* GetLibraryFunctionAddress(void* pLibrary, const char* pFunctionName) {
        if (!pLibrary) {
            SRHalt("PlatformWindows::GetLibraryFunctionAddress() : library is nullptr!");
            return nullptr;
        }

        void* pFunction = reinterpret_cast<void*>(::GetProcAddress(static_cast<HMODULE>(pLibrary), pFunctionName));
        if (!pFunction) {
            SR_ERROR("PlatformWindows::GetLibraryFunctionAddress() : failed to get function address: {}", pFunctionName);
            return nullptr;
        }

        return pFunction;
    }

    bool IsLibraryModuleLoaded(const SR_UTILS_NS::Path& path) {
      	SRHalt("PlatformWindows::IsLibraryModuleLoaded() : not suitable for Windows platform!");
        return false;
    }

    void TextToClipboard(const String& text) {
        if (text.empty()) {
            SR_WARN("Platform::TextToClipboard() : text is empty!");
            return;
        }

        HGLOBAL glob = GlobalAlloc(GMEM_FIXED, text.size() + 1);
        memcpy(glob, text.c_str(), text.size() + 1);

        if (OpenClipboard(NULL)) {
            EmptyClipboard();
            SetClipboardData(CF_TEXT, glob);
            CloseClipboard();
        }
        else
            SR_ERROR("Platform::TextToClipboard() : failed to open clipboard!");
    }

    class COleInitialize {
    public:
        COleInitialize() : m_hr(OleInitialize(NULL)) { }
        ~COleInitialize() { if (SUCCEEDED(m_hr)) OleUninitialize(); }
        operator HRESULT() const { return m_hr; }
        HRESULT m_hr;
    };

    void SetCurrentProcessDirectory(const SR_UTILS_NS::Path& directory) {
        SetCurrentDirectory(directory.CStr());
    }

    ///функция для копирования файла/файлов в буфер обмена
    void CopyFilesToClipboard(std::list<SR_UTILS_NS::Path> paths) {

        // calculate *bytes* needed for memory allocation
        int clpSize = sizeof(DROPFILES);
        for (auto &&path:paths)
            clpSize += sizeof(TCHAR) * (_tcslen(path.ToString().c_str()) + 1); // + 1 => '\0'
        clpSize += sizeof(TCHAR); // two \0 needed at the end

        // allocate the zero initialized memory
        HDROP hdrop   = (HDROP)GlobalAlloc(GHND, clpSize);
        DROPFILES* df = (DROPFILES*)GlobalLock(hdrop);
        df->pFiles    = sizeof(DROPFILES); // string offset
#ifdef _UNICODE
        df->fWide     = TRUE; // unicode file names
#endif // _UNICODE

        // copy paths to the allocated memory
        TCHAR* dstStart = (TCHAR*)&df[1];
        for (auto &&path:paths)
        {
            // deprecated
            //_tcscpy(dstStart, path.ToString().c_str());

            _tcscpy_s(dstStart, path.ToString().length() + 1, path.ToString().c_str());

            dstStart = &dstStart[_tcslen(path.c_str()) + 1]; // + 1 => get beyond '\0'
        }
        GlobalUnlock(hdrop);

        // prepare the clipboard
        OpenClipboard(NULL);
        EmptyClipboard();
        SetClipboardData(CF_HDROP, hdrop);
        CloseClipboard();
    }

    bool IsRunningUnderDebugger() {
        return ::IsDebuggerPresent() == TRUE;
    }

    ///функция для получения файла/файлов из буфер обмена
    void PasteFilesFromClipboard(const SR_UTILS_NS::Path &topath) {
        SRHalt("PlatformWindows::PasteFilesFromClipboard() : not implemented!");
        /*if(!topath.IsDir()) {
            return;
        }

        if (IsClipboardFormatAvailable(CF_HDROP)) { ///CF_HDROP - формат списка файлов
            std::list<SR_UTILS_NS::Path> paths;

            OpenClipboard(NULL);
            HDROP hDrop = static_cast<HDROP>(GetClipboardData(CF_HDROP));
            CloseClipboard();

            const uint64_t size = 32768;
            String buffer;
            buffer.resize(size);
            for (int i = 0; i < DragQueryFileA(hDrop,0xFFFFFFFF,NULL,NULL); i++) {
                DragQueryFileA(hDrop,i,&buffer[0],size);
                auto path = SR_UTILS_NS::Path(buffer);
                Copy(path,topath.Concat(path.GetBaseNameAndExt()));
            }
        } else {
            return;
        }*/
    }

    KeyboardState GetSystemKeyboardState() {
        GetKeyState(0);
        uint8_t keycodes[256];
        if (::GetKeyboardState(&keycodes[0])) {
            KeyboardState keyboardState;
            for (size_t i = 0; i < 256; ++i) {
                keyboardState.keyStates[i] = keycodes[i] >> 7 != 0;
            }
            return keyboardState;
        }
        SR_ERROR("Platform::GetSystemKeyboardState() : failed to get keyboard state!");
        return KeyboardState();
    }

    String GetClipboardText() {
        String text;

        if (OpenClipboard(NULL)) {
            HANDLE hData = GetClipboardData(CF_TEXT);

            if (hData == nullptr)
                return text;

            const uint64_t size = GlobalSize(hData);
            if (size > 0) {
                char *pszText = static_cast<char *>(GlobalLock(hData));

                text.resize(size);
                memcpy(text.data(), pszText, size);

                GlobalUnlock(hData);
            }

            CloseClipboard();

            return text;
        }

        SR_ERROR("Platform::GetClipboardText() : failed to open clipboard!");

        return text;
    }

    void ClearClipboard() {
        if (OpenClipboard(NULL)) {
            EmptyClipboard();
            CloseClipboard();
        }
        else
            SR_ERROR("Platform::ClearClipboard() : failed to open clipboard!");
    }

    SR_MATH_NS::FVector2 GetMousePos() {
        POINT p;
        GetCursorPos(&p);
        return Math::FVector2(p.x, p.y);
    }

    MouseState GetMouseState() {
        MouseState state;
        state.position = GetMousePos();
        state.buttonStates[0] = GetKeyState(VK_LBUTTON) & 0x8000;
        state.buttonStates[1] = GetKeyState(VK_RBUTTON) & 0x8000;
        state.buttonStates[2] = GetKeyState(VK_MBUTTON) & 0x8000;
        state.buttonStates[3] = GetKeyState(VK_XBUTTON1) & 0x8000;
        state.buttonStates[4] = GetKeyState(VK_XBUTTON2) & 0x8000;
        return state;
    }

    void Sleep(uint64_t milliseconds) {
        SR_TRACY_ZONE;
        ::Sleep(static_cast<DWORD>(milliseconds));
    }

    bool SleepPrecise(uint64_t microseconds) {
        SR_TRACY_ZONE;

        /// CREATE_WAITABLE_TIMER_HIGH_RESOLUTION есть не во всех SDK, до Windows 10 1803 таймер с ним не создаётся
        constexpr DWORD highResolutionFlag = 0x00000002;

        struct TimerHolder {
            HANDLE handle = CreateWaitableTimerExW(nullptr, nullptr, highResolutionFlag, TIMER_MODIFY_STATE | SYNCHRONIZE);

            ~TimerHolder() {
                if (handle) {
                    CloseHandle(handle);
                }
            }
        };

        thread_local TimerHolder timer;
        if (!timer.handle) {
            return false;
        }

        /// Отрицательное значение - относительное время в единицах по 100 нс
        LARGE_INTEGER dueTime;
        dueTime.QuadPart = -static_cast<LONGLONG>(microseconds) * 10;
        if (!SetWaitableTimer(timer.handle, &dueTime, 0, nullptr, nullptr, FALSE)) {
            return false;
        }

        return WaitForSingleObject(timer.handle, INFINITE) == WAIT_OBJECT_0;
    }

    uint64_t GetProcessUsedMemory() {
        SR_TRACY_ZONE;
#ifdef SR_MINGW
#else
        PROCESS_MEMORY_COUNTERS pmc;
        BOOL result = GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *) &pmc, sizeof(pmc));
        if (result) {
            return static_cast<uint64_t>(pmc.PeakWorkingSetSize);
        }
#endif

        return -1;
    }

    void SetSamePermissions(const SR_UTILS_NS::Path& path) {
        SRHaltOnce("Platform::SetSamePermissions() : is not implemented!");
    }

    void SetThreadPriority(void *nativeHandle, ThreadPriority priority) {
        int32_t winPriority = 0;

        switch (priority) {
            case ThreadPriority::SR_THREAD_PRIORITY_ABOVE_NORMAL:
                winPriority = THREAD_PRIORITY_ABOVE_NORMAL;
                break;
            case ThreadPriority::SR_THREAD_PRIORITY_BELOW_NORMAL:
                winPriority = THREAD_PRIORITY_BELOW_NORMAL;
                break;
            case ThreadPriority::SR_THREAD_PRIORITY_HIGHEST:
                winPriority = THREAD_PRIORITY_HIGHEST;
                break;
            case ThreadPriority::SR_THREAD_PRIORITY_IDLE:
                winPriority = THREAD_PRIORITY_IDLE;
                break;
            case ThreadPriority::SR_THREAD_PRIORITY_LOWEST:
                winPriority = THREAD_PRIORITY_LOWEST;
                break;
            case ThreadPriority::SR_THREAD_PRIORITY_NORMAL:
                winPriority = THREAD_PRIORITY_NORMAL;
                break;
            case ThreadPriority::SR_THREAD_PRIORITY_TIME_CRITICAL:
                winPriority = THREAD_PRIORITY_TIME_CRITICAL;
                break;
            default:
                SRAssert(false);
                return;
        }

        auto&& result = ::SetThreadPriority(static_cast<HANDLE>(nativeHandle), winPriority);

        if (result == FALSE) {
            SR_ERROR("Platform::SetThreadPriority() : failed to set thread priority!");
        }
    }

    void Terminate(bool isError) {
        if (isError) {
            SR_PLATFORM_NS::WriteConsoleError("Function \"Terminate\" has been called... >_<\n" + SR_UTILS_NS::GetStacktrace());
            SR_UTILS_NS::Breakpoint();
        }
        else {
            SR_PLATFORM_NS::WriteConsoleLog("Function \"Terminate\" has been called...\n" + SR_UTILS_NS::GetStacktrace());
        }
#ifdef SR_ANDROID

#endif
#ifdef SR_MINGW

#else
        if (isError) {
            terminate();
        }
        else {
            exit(0);
        }
#endif
    }

    bool IsConsoleFocused() {
        return GetForegroundWindow() == GetCurrentProcess();
    }

    Path GetApplicationPath() {
        const std::size_t buf_len = 260;
        auto s = new TCHAR[buf_len];
        GetModuleFileName(GetModuleHandle(nullptr), s, buf_len);
        Path appPath(s);
        delete[] s;
        return appPath;
    }

    Path GetApplicationDirectory() {
        return GetApplicationPath().GetFolder();
    }

    std::optional<Path> GetApplicationCachePath() {
        return std::nullopt;
    }

    std::optional<Path> GetApplicationDataPath() {
        return std::nullopt;
    }

    std::optional<Path> GetApplicationLogPath() {
        return std::nullopt;
    }

    String GetApplicationName() {
        const std::size_t buf_len = 260;
        auto s = new TCHAR[buf_len];
        auto path_len = GetModuleFileName(GetModuleHandle(nullptr), s, buf_len);
        return Path(s).GetBaseNameAndExt();
    }

    bool FileIsHidden(const Path &path) {
        const DWORD attributes = GetFileAttributes(path.CStr());
        if (attributes & FILE_ATTRIBUTE_HIDDEN)
            return true;

        return false;
    }

    void OpenFile(const SR_UTILS_NS::Path& path, const String& args) {
        STARTUPINFO si;
        PROCESS_INFORMATION pi;

        ZeroMemory(&si, sizeof(si));
        si.cb = sizeof(si);
        ZeroMemory(&pi, sizeof(pi));

        /// start the program up
        CreateProcess(path.c_str(), /// the path
            const_cast<char*>(args.c_str()),
            NULL, /// Process handle not inheritable
            NULL, /// Thread handle not inheritable
            FALSE, /// Set handle inheritance to FALSE
            0, /// No creation flags
            NULL, /// Use parent's environment block
            NULL, /// Use parent's starting directory
            &si, /// Pointer to STARTUPINFO structure
            &pi  /// Pointer to PROCESS_INFORMATION structure (removed extra parentheses)
        );

        // Close process and thread handles.
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }

    void SelfOpen() {
        auto&& exe = SR_PLATFORM_NS::GetApplicationPath();
        OpenFile(exe, "");
    }

    void Unzip(const SR_UTILS_NS::Path& source, const SR_UTILS_NS::Path& destination, bool replace) {
		//TODO: Add support for the 'replace' argument.
        destination.CreateDirectories();
        String command = "tar -xf " + source.ToString() + " -C " + destination.ToString();
        system(command.c_str());
    }

    SR_MATH_NS::UVector2 GetScreenResolution() {
        const HDC hdc = GetDC(NULL);
        const int32_t w = GetDeviceCaps(hdc, HORZRES);
        const int32_t h = GetDeviceCaps(hdc, VERTRES);
        ReleaseDC(NULL, hdc);
        return SR_MATH_NS::UVector2(w, h);
    }

    String GetSystemLanguage() {
        char code[16] = {};
        if (GetLocaleInfoA(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), LOCALE_SISO639LANGNAME, code, sizeof(code)) == 0) {
            return String();
        }
        return String(code);
    }

    double_t GetScreenDPI() {
        const HDC hdc = GetDC(NULL);
        const int32_t ret = GetDeviceCaps(hdc, LOGPIXELSX);
        ReleaseDC(NULL, hdc);
        return ret;
    }

    bool IsAbsolutePath(const StringView path) {
        return path.size() >= 2 && path[1] == ':';
    }

    void OpenWithAssociatedApp(const Path &path){
        ShellExecuteA(NULL, "open", path.ToString().c_str(), NULL, NULL, SW_SHOWDEFAULT);
    }

    Vector<SR_MATH_NS::UVector2> GetScreenResolutions() {
        Vector<SR_MATH_NS::UVector2> resolutions;

        resolutions.reserve(64);

        DEVMODE dm = { 0 };
        dm.dmSize = sizeof(dm);

        for (uint32_t iModeNum = 0; EnumDisplaySettings(NULL, iModeNum, &dm) != 0; ++iModeNum) {
            auto&& resolution = SR_MATH_NS::UVector2(dm.dmPelsWidth, dm.dmPelsHeight);

            if (std::find(resolutions.begin(), resolutions.end(), resolution) != resolutions.end()) {
                continue;
            }

            resolutions.emplace_back(resolution);
        }

        if (resolutions.empty()) {
            SR_LOG("Platform::GetScreenResolutions() : failed to get screen resolutions, returning default 400x400");
            resolutions.emplace_back(SR_MATH_NS::UVector2(400, 400));
        }

        return resolutions;
    }

    void SetMousePos(const SR_MATH_NS::IVector2& pos) {
        ::SetCursorPos(pos.x, pos.y);
    }

    void SetCursorVisible(bool isVisible) {
        ::ShowCursor(isVisible);

        // if (!isVisible) {
        //     ::SetCursor(nullptr);
        //     return;
        // }
        //
        // HINSTANCE hInstance = ::GetModuleHandle(NULL);  // get a handle to the app's instance
        // HCURSOR hCursor = ::LoadCursor(hInstance, MAKEINTRESOURCE(IDC_ARROW));  // load a cursor
        // ::SetCursor(hCursor);
    }

    static HWND gWindowsPlatformWindow = nullptr;

    void ConfineCursor() {
        if (!gWindowsPlatformWindow) {
            // Получаем дескриптор окна - можно заменить на своё окно
            gWindowsPlatformWindow = GetForegroundWindow();
        }

        RECT rect;
        if (GetWindowRect(gWindowsPlatformWindow, &rect)) {
            ClipCursor(&rect);
        }
    }

    void ReleaseCursorConfinement() {
        ClipCursor(nullptr);
    }

    PlatformType GetType() {
        return PlatformType::Windows;
    }

    void SetEnvironmentVar(const std::string_view& name, const std::string_view& value) {
        SetEnvironmentVariableA(name.data(), value.data());
    }

    String ExecuteCommand(const String& command, const Vector<String>& env) {
        HANDLE hReadPipe, hWritePipe;
        SECURITY_ATTRIBUTES sa = { sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE };
        if (!CreatePipe(&hReadPipe, &hWritePipe, &sa, 0)) {
            return "Pipe creation failed";
        }

        // Получаем текущее окружение
        LPCH envStrings = GetEnvironmentStringsA();
        if (!envStrings) {
            return "Failed to get environment strings";
        }

        // Скопировать окружение в модифицируемую структуру
        Vector<char> newEnv;
        LPCH ptr = envStrings;
        while (*ptr) {
            StringView entry(ptr);
            newEnv.insert(newEnv.end(), entry.begin(), entry.end());
            newEnv.push_back('\0');
            ptr += entry.size() + 1;
        }

        for (const auto& entry : env) {
            newEnv.insert(newEnv.end(), entry.begin(), entry.end());
            newEnv.push_back('\0');
        }
        newEnv.push_back('\0');
        newEnv.push_back('\0'); // двойной ноль — конец окружения

        STARTUPINFO si = { sizeof(STARTUPINFO) };
        PROCESS_INFORMATION pi;
        si.hStdOutput = hWritePipe;
        si.hStdError = hWritePipe;
        si.dwFlags |= STARTF_USESTDHANDLES;

        if (!CreateProcess(nullptr, (LPSTR)command.c_str(), nullptr, nullptr, TRUE, 0, newEnv.data(), nullptr, &si, &pi)) {
            CloseHandle(hReadPipe);
            CloseHandle(hWritePipe);
            return "Process creation failed";
        }

        CloseHandle(hWritePipe); // Закрываем ненужную часть пайпа

        String result;
        char buffer[128];
        DWORD bytesRead;
        while (::ReadFile(hReadPipe, buffer, sizeof(buffer) - 1, &bytesRead, nullptr) && bytesRead > 0) {
            buffer[bytesRead] = '\0';
            result += buffer;
        }

        CloseHandle(hReadPipe);
        WaitForSingleObject(pi.hProcess, INFINITE);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);

        return result;
    }

    bool DownloadFile(const String& url, const Path& outputPath) {
        SR_LOG("Platform::DownloadFile() : downloading file from url: {}", url);

        if (!outputPath.CreateDirectories()) {
            SR_ERROR("Platform::DownloadFile() : failed to create output path: {}", outputPath.ToStringRef());
            return false;
        }

        HINTERNET hInternet = InternetOpenA("SREngine", INTERNET_OPEN_TYPE_DIRECT, NULL, NULL, 0);
        if (!hInternet) {
            SR_ERROR("Platform::DownloadFile() : failed to open internet: {}", GetLastErrorAsString());
            return false;
        }

        HINTERNET hUrl = InternetOpenUrlA(hInternet, url.c_str(), NULL, 0, INTERNET_FLAG_RELOAD, 0);
        if (!hUrl) {
            SR_ERROR("Platform::DownloadFile() : failed to open URL: {}", GetLastErrorAsString());
            InternetCloseHandle(hInternet);
            return false;
        }

        std::ofstream file(outputPath.ToStringRef(), std::ios::binary);
        char buffer[4096];
        DWORD bytesRead;

        while (InternetReadFile(hUrl, buffer, sizeof(buffer), &bytesRead) && bytesRead) {
            file.write(buffer, bytesRead);
        }

        file.close();
        InternetCloseHandle(hUrl);
        InternetCloseHandle(hInternet);

        SR_LOG("Platform::DownloadFile() : file downloaded successfully to: {}", outputPath.ToStringRef());

        return true;
    }

    void ShowWindow(void* pHandle, ShowWindowActionType action) {
        switch (action) {
            case ShowWindowActionType::Show:
                ::ShowWindow(static_cast<HWND>(pHandle), SW_SHOW);
                break;
            case ShowWindowActionType::Hide:
                ::ShowWindow(static_cast<HWND>(pHandle), SW_HIDE);
                break;
            case ShowWindowActionType::Minimize:
                ::ShowWindow(static_cast<HWND>(pHandle), SW_MINIMIZE);
                break;
            case ShowWindowActionType::Maximize:
                ::ShowWindow(static_cast<HWND>(pHandle), SW_MAXIMIZE);
                break;
            case ShowWindowActionType::Restore:
                ::ShowWindow(static_cast<HWND>(pHandle), SW_RESTORE);
            default:
                SRHalt("Platform::ShowWindow() : unknown action type!");
                break;
        }
    }

    bool SetExecutableIcon(const SR_UTILS_NS::Path& executable, SR_UTILS_NS::StringView icon) {
        SR_TRACY_ZONE;

        static constexpr SizeType directorySize = 6;
        static constexpr SizeType fileEntrySize = 16;
        static constexpr SizeType groupEntrySize = 14;
        static constexpr WORD iconResourceType = 3;
        static constexpr WORD groupIconResourceType = 14;
        static constexpr WORD groupIconId = 1;

        uint16_t reserved = 0;
        uint16_t type = 0;
        uint16_t count = 0;
        if (icon.size() >= directorySize) {
            memcpy(&reserved, icon.data(), sizeof(reserved));
            memcpy(&type, icon.data() + 2, sizeof(type));
            memcpy(&count, icon.data() + 4, sizeof(count));
        }
        if (reserved != 0 || type != 1 || count == 0 || icon.size() < directorySize + count * fileEntrySize) {
            SR_ERROR("Platform::SetExecutableIcon() : invalid icon data.");
            return false;
        }

        const String physicalPath(executable.ToStringView());
        const int32_t size = MultiByteToWideChar(CP_UTF8, 0, physicalPath.c_str(), -1, nullptr, 0);
        if (size <= 0) {
            return false;
        }
        Vector<wchar_t> widePath(size);
        if (!MultiByteToWideChar(CP_UTF8, 0, physicalPath.c_str(), -1, widePath.data(), size)) {
            return false;
        }

        HANDLE hUpdate = BeginUpdateResourceW(widePath.data(), FALSE);
        if (!hUpdate) {
            SR_ERROR("Platform::SetExecutableIcon() : failed to open executable resources!\n\tPath: {}\n\tError code: {}", physicalPath, GetLastError());
            return false;
        }

        const WORD language = MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL);
        String group;
        group.resize(directorySize + count * groupEntrySize, '\0');
        memcpy(group.data(), icon.data(), directorySize);

        for (uint16_t i = 0; i < count; ++i) {
            const char* pEntry = icon.data() + directorySize + i * fileEntrySize;
            uint32_t imageSize = 0;
            uint32_t imageOffset = 0;
            memcpy(&imageSize, pEntry + 8, sizeof(imageSize));
            memcpy(&imageOffset, pEntry + 12, sizeof(imageOffset));
            if (imageOffset > icon.size() || imageSize > icon.size() - imageOffset) {
                EndUpdateResourceW(hUpdate, TRUE);
                SR_ERROR("Platform::SetExecutableIcon() : icon image {} is out of bounds.", i);
                return false;
            }

            const WORD id = static_cast<WORD>(i + 1);
            if (!UpdateResourceW(hUpdate, MAKEINTRESOURCEW(iconResourceType), MAKEINTRESOURCEW(id), language,
                const_cast<char*>(icon.data() + imageOffset), imageSize))
            {
                EndUpdateResourceW(hUpdate, TRUE);
                SR_ERROR("Platform::SetExecutableIcon() : failed to write icon image!\n\tError code: {}", GetLastError());
                return false;
            }

            char* pGroupEntry = group.data() + directorySize + i * groupEntrySize;
            memcpy(pGroupEntry, pEntry, 12);
            memcpy(pGroupEntry + 12, &id, sizeof(id));
        }

        if (!UpdateResourceW(hUpdate, MAKEINTRESOURCEW(groupIconResourceType), MAKEINTRESOURCEW(groupIconId), language,
            group.data(), static_cast<DWORD>(group.size())))
        {
            EndUpdateResourceW(hUpdate, TRUE);
            SR_ERROR("Platform::SetExecutableIcon() : failed to write icon group!\n\tError code: {}", GetLastError());
            return false;
        }

        if (!EndUpdateResourceW(hUpdate, FALSE)) {
            SR_ERROR("Platform::SetExecutableIcon() : failed to save executable resources!\n\tError code: {}", GetLastError());
            return false;
        }

        return true;
    }
}
