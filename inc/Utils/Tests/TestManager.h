//
// Created by innerviewer on 2024-03-18.
//

#ifndef SR_ENGINE_COMMON_TESTS_TEST_MANAGER_H
#define SR_ENGINE_COMMON_TESTS_TEST_MANAGER_H

#include <Utils/Common/Singleton.h>
#include <Utils/Common/Coroutine.h>
#include <Utils/Common/Enumerations.h>
#include <Utils/Resources/Asset.h>

namespace SR_UTILS_NS {
    SR_ENUM_NS_CLASS_T(TestExecutionResult, uint8_t,
        Success,
        Error,
        Fatal,
        Skipped,
        Count
    );

    /// @abstract @noCopyable @noMovable
    class SR_COMMON_DLL_API ITestController : public SR_UTILS_NS::Serializable, public SR_HTYPES_NS::RefObject<ITestController> {
        SR_CLASS()
    public:
        using Ptr = SR_HTYPES_NS::Ref<ITestController>;
        using OriginType = ITestController;

    public:
        ITestController();

    public:
        virtual TestExecutionResult Run() {
            SRHalt("Abstract method called!");
            return TestExecutionResult::TestExecutionResultMAX;
        }

        SR_NODISCARD virtual uint32_t GetTotalTestsCount() const { return 1; }

    };

    class TestGroupController : public ITestController {
        SR_CLASS()
    public:
        using Ptr = SR_HTYPES_NS::Ref<TestGroupController>;

    public:
        TestExecutionResult Run() override;
        SR_NODISCARD uint32_t GetTotalTestsCount() const override;

    private:
        /// @property
        Vector<ITestController::Ptr> m_tests;

    };

    class TestManagerAsset : public SR_UTILS_NS::Asset {
        SR_CLASS()
    public:
        using Ptr = SR_HTYPES_NS::Ref<TestManagerAsset>;

    public:
        /// @property
        Vector<ITestController::Ptr> m_tests;

    };

    class SR_COMMON_DLL_API TestManager : public Singleton<TestManager> {
        SR_REGISTER_SINGLETON(TestManager)
    public:
        SR_NODISCARD TestExecutionResult RunAll();
        /// Окружение без окна и проекта: лог в папке приложения, ресурсы движка и папка данных пользователя в VFS,
        /// ResourceManager и кеш. В нём можно создавать объекты сцены и ресурсы, как это делают тесты
        SR_NODISCARD bool InitializeEnvironment(StringView logName, bool& embeddedResources);
        SR_NODISCARD bool HasFatalError() const { return m_hasFatalError; }

        void OnTestResult(TestExecutionResult result);

    private:
        SR_NODISCARD TestExecutionResult CheckLogIsClean() const;

        TestManagerAsset::Ptr m_pTestManagerAsset;
        std::array<uint32_t, static_cast<uint32_t>(TestExecutionResult::Count)> m_testResults;

        bool m_hasFatalError = false;

    };
}

#endif //SR_ENGINE_COMMON_TESTS_TEST_MANAGER_H
