// 
// Created by innerviewer on 2025-04-15.
//

#ifndef SR_ENGINE_COMMON_CLI_MANAGER_H
#define SR_ENGINE_COMMON_CLI_MANAGER_H

#include <Utils/Common/Singleton.h>
#include <Utils/Common/Enumerations.h>
#include <Utils/FileSystem/Path.h>
#include <Utils/Math/Mathematics.h>
#include <Utils/Types/Optional.h>

namespace SR_UTILS_NS {
    SR_ENUM_NS_STRUCT_T(CLIFlags, uint64_t,
        None = 0,
        UnitTests          = 1 << 0,
        ContinueAfterTests = 1 << 1,
        DeleteOldApp       = 1 << 2,
        Headless           = 1 << 3,
        Validation         = 1 << 4,
        ErrorWarnAsAssert  = 1 << 5,
        DisableEditor      = 1 << 6,
        NoGpuAssist        = 1 << 7,
        NoSystemInput      = 1 << 8,
        Mute               = 1 << 9,
        NoMods             = 1 << 10
    );

    SR_ENUM_NS_STRUCT_T(CLIOptions, uint32_t,
        Resources,
        LogDir,
        RunScene,
        GameLink,
        GitHubAuthToken,
        WindowRect,
        AutomationPort,
        AutomationFile,
        ExtraMods,
        ExportReference
    );

    class SR_COMMON_DLL_API CLIManager : public SR_UTILS_NS::Singleton<CLIManager> {
        SR_REGISTER_SINGLETON(CLIManager);
    public:
        void Init(int argc, char** argv);
        void Init(const Vector<String>& args);

        void SetProjectPath(const Optional<Path>& path) { m_projectPath = path; }

        SR_NODISCARD bool IsFlagPresent(CLIFlags flag) const;
        SR_NODISCARD bool IsHeadlessMode() const;
        SR_NODISCARD bool IsAppOpenedByProjectFile() const;
        SR_NODISCARD Optional<String> GetOptionValue(CLIOptions option);
        SR_NODISCARD const Map<CLIOptions, Optional<String>>& GetOptions() const { return m_options; }
        SR_NODISCARD CLIFlags GetFlags() const { return m_flags; }
        SR_NODISCARD const Optional<Path>& GetProjectPath() const { return m_projectPath; }
        /// Аргументы "+команда параметры...": движок их не разбирает, а отдает игре строками "команда параметры"
        SR_NODISCARD const Vector<String>& GetLaunchCommands() const { return m_launchCommands; }

    public:
        bool IsSingletonCanBeDestroyed() const override { return false; }

    private:
        Map<CLIOptions, Optional<String>> m_options;
        CLIFlags m_flags = CLIFlags::None;
        Optional<Path> m_projectPath;
        Vector<String> m_launchCommands;
    };
}

#endif //SR_ENGINE_COMMON_CLI_MANAGER_H
