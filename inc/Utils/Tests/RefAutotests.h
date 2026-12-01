//
// Created by Monika on 01.12.2026.
//

#ifndef SR_ENGINE_UTILS_REF_AUTO_TESTS_H
#define SR_ENGINE_UTILS_REF_AUTO_TESTS_H

#include <Utils/Tests/TestManager.h>
#include <Utils/Types/RefPool.h>

namespace SR_UTILS_NS {
    namespace RefAutoTests {
        class ExternalObject : public SR_HTYPES_NS::RefObject<ExternalObject, SR_UTILS_NS::RefOwnership::External> {
        public:
            ExternalObject() = default;
            virtual ~ExternalObject();

            void DoSomething();
            void DestroySelf();

            inline static int32_t destroyedCount = 0;

        private:
            SR_UTILS_NS::Vector<int32_t> m_data;

        };

        class ExternalObjectDerived : public ExternalObject { };

        class SharedObject final : public SR_HTYPES_NS::RefObject<SharedObject> {
        public:
            SharedObject() = default;
            ~SharedObject();

            SR_HTYPES_NS::Ref<SharedObject> pNext;
            SR_HTYPES_NS::WeakRef<SharedObject> pPrevious;

            inline static int32_t destroyedCount = 0;
            inline static bool previousAliveOnDestroy = false;

        };

        class PlainBase {
        public:
            virtual ~PlainBase();

            int32_t baseValue = 1;

            inline static int32_t destroyedCount = 0;

        };

        class PlainOther {
        public:
            virtual ~PlainOther() = default;

            int32_t otherValue = 2;

        };

        /// PlainBase is not at the start of the object, so a wrong pointer in the deleter breaks the heap
        class PlainDerived : public PlainOther, public PlainBase { };

        class PooledObject final : public SR_HTYPES_NS::RefObject<PooledObject> {
        public:
            explicit PooledObject(int32_t value);
            ~PooledObject();

            SR_NODISCARD static SR_HTYPES_NS::RefPool<PooledObject, 4>& GetRefPool();

            int32_t value = 0;

            inline static int32_t destroyedCount = 0;

        };
    }

    class RefTest : public SR_UTILS_NS::ITestController {
        SR_CLASS()
    public:
        SR_UTILS_NS::TestExecutionResult Run() override;

    private:
        void Check(bool condition, SR_UTILS_NS::StringView message);

        void TestBasics();
        void TestExternalOwnership();
        void TestResurrection();
        void TestWeakOutlivesStrong();
        void TestNonIntrusiveCasts();
        void TestDirectDelete();
        void TestDestroyCascade();
        void TestLock();
        void TestPool();
        void TestThreads();

    private:
        bool m_success = true;

    };
}

#endif //SR_ENGINE_UTILS_REF_AUTO_TESTS_H
