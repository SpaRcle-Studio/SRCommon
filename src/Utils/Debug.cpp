//
// Created by Nikita on 16.11.2020.
//

#include <Utils/Debug.h>
#include <Utils/FileSystem/FileSystem.h>
#include <Utils/FileSystem/DirectoryVFSBackend.h>
#include <Utils/FileSystem/VFS.h>
#include <Utils/Common/CLIManager.h>
#include <Utils/Resources/ResourceManager.h>
#include <Utils/Platform/Stacktrace.h>
#include <Utils/Platform/Platform.h>
#include <Utils/Common/Breakpoint.h>
#include <Utils/Memory/MemoryLiterals.h>

#ifdef SR_COMMON_GIT_METADATA
    #include <git.h>
#endif

#include <Codegen/Debug.generated.hpp>

namespace SR_UTILS_NS {
    /// thread_local не экспортируется из DLL, поэтому доступ только через Begin/EndExpectedErrors
    static thread_local uint32_t g_expectedErrorsDepth = 0;

    void Debug::BeginExpectedErrors() {
        ++g_expectedErrorsDepth;
    }

    void Debug::EndExpectedErrors() {
        SRAssert(g_expectedErrorsDepth > 0);
        if (g_expectedErrorsDepth > 0) {
            --g_expectedErrorsDepth;
        }
    }

    void Debug::Print(StringView rawMsg, DebugLogType type) {
        SR_TRACY_ZONE;
        SR_LOCK_GUARD;

        if (!m_isInit) {
            SR_PLATFORM_NS::WriteConsoleError("Debug::Print() : debugger isn't initialized!\n\tMessage: {}{}{}"_format(rawMsg, "\n", SR_UTILS_NS::GetStacktrace()));
            Breakpoint();
            return;
        }

        const bool isExpected = g_expectedErrorsDepth > 0 && (type == DebugLogType::Warn || type == DebugLogType::Error || type == DebugLogType::VulkanError);
        if (isExpected) {
            type = DebugLogType::Log;
        }

        switch (type) {
            case DebugLogType::Warn:
                ++m_countWarnings;
                break;
            case DebugLogType::Assert:
                ++m_countAsserts;
                ++m_countErrors;
                break;
            case DebugLogType::Error:
            case DebugLogType::VulkanError:
                ++m_countErrors;
                break;
            case DebugLogType::ScriptError:
                ++m_countScriptErrors;
                break;
            default:
                break;
        }

        if (CLIManager::Instance().IsFlagPresent(CLIFlags::ErrorWarnAsAssert)) {
            if (type == DebugLogType::Warn || type == DebugLogType::Error || type == DebugLogType::VulkanError) {
                type = DebugLogType::Assert;
            }
        }

        for (auto&& listener : m_listeners) {
            listener.second(rawMsg, type);
        }

        auto&& m_messageBuffer = m_message.text;
        auto&& m_messagePrefixBuffer = m_message.prefix;
        auto&& m_messageMemoryBuffer = m_message.memory;
        m_messageBuffer = rawMsg;
        m_message.type = type;

    #ifndef SR_EMSCRIPTEN
        if (type == DebugLogType::Assert) {
            m_messageBuffer.append("\nStack trace:\n").append(GetStacktrace());
        }
    #endif

        m_messageBuffer.append("\n");

        m_messagePrefixBuffer.clear();
        m_messageMemoryBuffer.clear();

        m_messagePrefixBuffer += "[";
        m_messagePrefixBuffer += SR_UTILS_NS::EnumReflector::ToStringAtom(type).ToStringView();
        m_messagePrefixBuffer += "] [";
        m_messagePrefixBuffer += SR_UTILS_NS::GetThisThreadId().ToStringView();
        m_messagePrefixBuffer += isExpected ? "] [Expected] " : "] ";

        if (m_showUseMemory) {
            FormatTo(m_messageMemoryBuffer, "<{} MB> ", static_cast<uint32_t>(SR_PLATFORM_NS::GetProcessUsedMemory() / 1024 / 1024));
        }

        if (m_asyncOutput) {
            {
                std::lock_guard lock(m_queueMutex);
                if (m_pendingMessageCount == m_pendingMessages.size()) {
                    m_pendingMessages.emplace_back();
                }
                m_pendingMessages[m_pendingMessageCount] = m_message;
                ++m_pendingMessageCount;
            }
            m_queueCondition.notify_one();
        }
        else {
            WriteMessage(m_message);
        }

        volatile static bool enableBreakPoints = true;
        if (type == DebugLogType::Assert && Platform::IsRunningUnderDebugger() && enableBreakPoints) {
            while (m_processingMessageCount > 0 || m_pendingMessageCount > 0) {
                SR_NOOP;
            }
            Breakpoint();
        }
    }

    bool Debug::ProcessMessages() {
        SR_TRACY_ZONE;

        {
            std::unique_lock lock(m_queueMutex);
            m_queueCondition.wait(lock, [this]() { return m_stopOutput || m_pendingMessageCount > 0; });
            if (m_pendingMessageCount == 0 && m_stopOutput) {
                return false;
            }
            m_pendingMessages.swap(m_outputMessages);
            m_processingMessageCount.store(m_pendingMessageCount);
            m_pendingMessageCount = 0;
        }

        for (SizeType messageIndex = 0; messageIndex < m_processingMessageCount; ++messageIndex) {
            WriteMessage(m_outputMessages[messageIndex]);
        }
        m_processingMessageCount = 0;
        return true;
    }

    void Debug::WriteMessage(const Message& message) {
        SR_TRACY_ZONE;
        auto&& m_messageBuffer = message.text;
        auto&& m_messagePrefixBuffer = message.prefix;
        auto&& m_messageMemoryBuffer = message.memory;
        const auto type = message.type;

        {
            if (SR_PLATFORM_NS::GetType() == PlatformType::Android) {
                std::lock_guard lock(SR_PLATFORM_NS::g_platformLogMutex);
                try {
                    m_messageFormatBuffer.clear();
                    m_messageFormatBuffer += m_messagePrefixBuffer;
                    m_messageFormatBuffer += m_messageBuffer;
                    if (IsErrorLogType(type)) {
                        SR_PLATFORM_NS::WriteConsoleError(m_messageFormatBuffer);
                    }
                    else if (IsWarningLogType(type)) {
                        SR_PLATFORM_NS::WriteConsoleWarn(m_messageFormatBuffer);
                    }
                    else {
                        SR_PLATFORM_NS::WriteConsoleLog(m_messageFormatBuffer);
                    }
                }
                catch (const std::exception& ex) {
                    std::cout << " Error while printing message: " << ex.what() << "\nMessage: " << m_messageBuffer << std::endl;
                }
            }
            else {
                SR_TRACY_ZONE_N("Console");
                std::lock_guard lock(SR_PLATFORM_NS::g_platformLogMutex);
                try {
                    fmt::print(fmt::fg(fmt::color::dark_gray) | fmt::emphasis::faint, "{}", m_messageMemoryBuffer);
                    fmt::print(GetTextStyleColorByLogType(type), "{}", m_messagePrefixBuffer);
                    fmt::print(fmt::emphasis::bold, "{}", m_messageBuffer);
                }
                catch (const std::exception& ex) {
                    std::cout << " Error while printing message: " << ex.what() << "\nMessage: " << m_messageBuffer << std::endl;
                }
            }

            {
                SR_TRACY_ZONE_N("Console flush");
                std::cout << std::flush;
            }

            if (m_file) {
                m_file << m_messageMemoryBuffer << m_messagePrefixBuffer << " " << m_messageBuffer;
                m_file.Flush();
            }
        }
    }

    void Debug::Initialize(const Path& logPath, bool ShowUsedMemory, Theme colorTheme) {
        if (m_isInit) {
            return;
        }

        m_theme = colorTheme;

        InitColorTheme();

        m_isInit = true;
        m_showUseMemory = ShowUsedMemory;
        m_message.prefix.reserve(128);

    #ifndef SR_EMSCRIPTEN
        m_logPath = logPath;
        if (!VFS::Instance().HaveMount(m_logPath)) {
            VFS::Instance().Mount(m_logPath, new SingleFileDirectoryVFSBackend(m_logPath), 0, true);
        }

        m_file = VFS::Instance().OpenFile(m_logPath, FileMode::Write);
        if (!m_file) {
            SR_PLATFORM_NS::WriteConsoleError("Debug::Init() : failed to open log file!\n\tLog path: {}"_format(m_logPath));
        }

        SR_PLATFORM_NS::SetCrashDumpDirectory(m_logPath.GetFolder());
    #endif

    #ifdef SR_THREADS_ALLOWED
        if (SR_PLATFORM_NS::IsSupportThreads()) {
            m_stopOutput = false;
            m_asyncOutput = true;
            SR_HTYPES_NS::Thread::Factory::Instance().Create(m_pOutputThread, [this]() {
                m_pOutputThread->Synchronize();
                return ProcessMessages();
            });
            m_pOutputThread->SetName("Logger");
        }
    #endif

    #ifndef SR_EMSCRIPTEN
        Print("Debugger has been initialized. \n\tLog path: {}"_format(m_logPath), DebugLogType::Debug);
    #endif

    #ifdef SR_COMMON_GIT_METADATA
        StringView dirty = git_AnyUncommittedChanges() ? "true" : "false";

        std::time_t timestamp = std::stoll(git_CommitDate());
        std::tm* timeUTC = std::gmtime(&timestamp);

        String gitMetadata = "Build Info: '{}' in '{}' (dirty: {}) by '{}' on\n\t{}"_format(
            StringView(git_CommitSHA1()).substr(0, 7),
            git_Branch(), dirty, git_AuthorName(), std::asctime(timeUTC)
        );

        Print(gitMetadata, DebugLogType::Info);
    #endif
    }

    void Debug::Log(StringView msg) { Print(msg, DebugLogType::Log); }
    void Debug::Success(StringView msg) { Print(msg, DebugLogType::Success); }
    void Debug::VulkanLog(StringView msg) { Print(msg, DebugLogType::VulkanLog); }
    void Debug::Info(StringView msg) { Print(msg, DebugLogType::Info); }
    void Debug::Graph(StringView msg) { Print(msg, DebugLogType::Graph); }
    void Debug::Vulkan(StringView msg) { Print(msg, DebugLogType::Vulkan); }
    void Debug::Shader(StringView msg) { Print(msg, DebugLogType::Shader); }
    void Debug::Script(StringView msg) { Print(msg, DebugLogType::Script); }
    void Debug::System(StringView msg) { Print(msg, DebugLogType::System); }
    void Debug::Warn(StringView msg) { Print(msg, DebugLogType::Warn);}
    void Debug::Error(StringView msg) { Print(msg, DebugLogType::Error); }
    void Debug::VulkanError(StringView msg) { Print(msg, DebugLogType::VulkanError); }

    uint64_t Debug::AddListener(SR_HTYPES_NS::Function<void(StringView message, DebugLogType type)> listener) {
        SR_LOCK_GUARD;
        const uint64_t id = m_nextListenerId++;
        m_listeners.emplace_back(id, std::move(listener));
        return id;
    }

    void Debug::RemoveListener(uint64_t id) {
        SR_LOCK_GUARD;
        for (SizeType i = 0; i < m_listeners.size(); ++i) {
            if (m_listeners[i].first == id) {
                m_listeners.erase(m_listeners.begin() + i);
                return;
            }
        }
    }

    bool Debug::Assert(StringView msg) { Print(msg, DebugLogType::Assert); return false; }
    void Debug::ScriptLog(StringView msg) { Print(msg, DebugLogType::ScriptLog); }
    void Debug::ScriptError(StringView msg) { Print(msg, DebugLogType::ScriptError); }

    void Debug::DeInitialize() {
        SR_LOCK_GUARD;

        if (!m_isInit) {
            SR_PLATFORM_NS::WriteConsoleError("Debug::DeInitialize() : debugger isn't initialized!\n");
            return;
        }

        if (m_countErrors == 0 && m_countWarnings == 0) {
            static const auto msg = "Debugger has been stopped with no errors and warnings!";
            Print(msg, DebugLogType::Debug);
        }
        else {
            const auto msg = "Debugger has been stopped with errors!\n\tErrors count: {}\n\tWarnings count: {}"_format(m_countErrors.load(), m_countWarnings.load());
            Print(msg, DebugLogType::Debug);
        }

        if (m_pOutputThread) {
            {
                std::lock_guard lock(m_queueMutex);
                m_stopOutput = true;
            }
            m_queueCondition.notify_one();
            m_pOutputThread->Join();
            m_asyncOutput = false;
            m_pOutputThread->Free();
            m_pOutputThread = nullptr;
        }

        m_file = {};
        m_isInit = false;
    }

    void Debug::FlushOnCrash(StringView crashMessage) {
        /// Мьютекс Debug не берётся: падение могло случиться внутри Print, пока он захвачен.
        if (!m_isInit || !m_file) {
            return;
        }

        /// Даём потоку логгера дописать текущую пачку, чтобы не писать в файл одновременно с ним.
        /// Если упал сам логгер, счётчик не обнулится, поэтому ожидание ограничено.
        for (uint32_t attempt = 0; attempt < 50 && m_processingMessageCount > 0; ++attempt) {
            SR_PLATFORM_NS::Sleep(10);
        }

        /// try_lock: очередь может держать поток, который сейчас и падает.
        if (m_queueMutex.try_lock()) {
            for (SizeType messageIndex = 0; messageIndex < m_pendingMessageCount; ++messageIndex) {
                auto&& message = m_pendingMessages[messageIndex];
                m_file << message.memory << message.prefix << " " << message.text;
            }
            m_pendingMessageCount = 0;
            m_queueMutex.unlock();
        }

        m_file << "[Crash] " << crashMessage;
        m_file.Flush();
    }

    void Debug::InitColorTheme() {
    #ifdef SR_WIN32
        if (!m_ColorThemeIsEnabled) {
            if (m_theme == Theme::Light)
                system("color 70");
        }
    #endif
        m_ColorThemeIsEnabled = true;
    }

    bool Debug::AssertOnceCheck(StringView msg) {
        SR_TRACY_ZONE;
        SR_SCOPED_LOCK;

        String message(msg);
        static SR_HTYPES_NS::FlatHashSet<String> asserts;

        if (asserts.count(message) == 0) {
            asserts.insert(message);
            return false;
        }

        return true;
    }

    void Debug::MakeCrash() {
        SR_SCOPED_LOCK;

        Assert("[Stacktrace]");
        System("Function \"MakeCrash\" has been called... >_<");
        for (long long int i = 0; ++i; (&i)[i] = i);
        // https://codengineering.ru/q/what-is-the-easiest-way-to-make-a-c-program-crash-24928
    }

    void Debug::TestPrint() {
        for (auto&& logTypeName : SR_UTILS_NS::EnumReflector::GetNames<DebugLogType>()) {
            Print("The quick brown fox jumps over the lazy dog.", SR_UTILS_NS::EnumReflector::FromString<DebugLogType>(logTypeName));
        }
    }

    void Debug::SetLevel(Debug::Level level) {
        m_level = level;
    }

    Debug::Level Debug::GetLevel() {
        return m_level;
    }

    bool Debug::IsInitialized() const {
        return m_isInit;
    }

    Debug::Debug() = default;
    Debug::~Debug() = default;

    bool IsErrorLogType(DebugLogType type) {
        return type == DebugLogType::Error || type == DebugLogType::ScriptError || type == DebugLogType::Assert
            || type == DebugLogType::VulkanError;
    }

    bool IsWarningLogType(DebugLogType type) {
        return type == DebugLogType::Warn;
    }

    fmt::text_style GetTextStyleColorByLogType(DebugLogType type) {
        static auto errorWarnStyle = fmt::emphasis::blink | fmt::emphasis::bold;
        switch (type) {
            case DebugLogType::Log: return fmt::fg(fmt::color::dark_cyan);
            case DebugLogType::Info: return fmt::fg(fmt::color::dark_magenta);
            case DebugLogType::Debug: return fmt::fg(fmt::color::blue_violet);
            case DebugLogType::Graph: return fmt::fg(fmt::color::green);
            case DebugLogType::Shader: return fmt::fg(fmt::color::lawn_green);
            case DebugLogType::Script: return fmt::fg(fmt::color::brown);
            case DebugLogType::System: return fmt::fg(fmt::color::sky_blue);
            case DebugLogType::Warn: return fmt::fg(fmt::color::yellow) | errorWarnStyle;
            case DebugLogType::Error: return fmt::fg(fmt::color::red) | errorWarnStyle;
            case DebugLogType::ScriptError: return fmt::fg(fmt::color::red) | errorWarnStyle;
            case DebugLogType::ScriptLog: return fmt::fg(fmt::color::peach_puff);
            case DebugLogType::Vulkan: return fmt::fg(fmt::color::deep_sky_blue);
            case DebugLogType::VulkanLog: return fmt::fg(fmt::color::deep_sky_blue);
            case DebugLogType::VulkanError: return fmt::fg(fmt::color::red) | errorWarnStyle;
            case DebugLogType::Assert: return fmt::fg(fmt::color::orange_red) | errorWarnStyle;
            case DebugLogType::Success: return fmt::fg(fmt::color::lime_green);
            case DebugLogType::Test: return fmt::fg(fmt::color::lime_green);
            default:
                return fmt::text_style(); /// NOLINT
        }
    }
}
