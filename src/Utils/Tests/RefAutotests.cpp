//
// Created by Monika on 01.12.2026.
//

#include <Utils/Tests/RefAutotests.h>
#include <Utils/Types/Thread.h>

#include <Codegen/RefAutotests.generated.hpp>

namespace SR_UTILS_NS::RefAutoTests {
    ExternalObject::~ExternalObject() {
        ++destroyedCount;
    }

    void ExternalObject::DoSomething() {
        m_data.push_back(5);
    }

    void ExternalObject::DestroySelf() {
        GetThis().AutoFree();
    }

    SharedObject::~SharedObject() {
        previousAliveOnDestroy = static_cast<bool>(pPrevious);
        ++destroyedCount;
    }

    PlainBase::~PlainBase() {
        ++destroyedCount;
    }

    PooledObject::PooledObject(int32_t value)
        : value(value)
    { }

    PooledObject::~PooledObject() {
        ++destroyedCount;
    }

    SR_HTYPES_NS::RefPool<PooledObject, 4>& PooledObject::GetRefPool() {
        static SR_HTYPES_NS::RefPool<PooledObject, 4>* pPool = new SR_HTYPES_NS::RefPool<PooledObject, 4>();
        return *pPool;
    }
}

namespace SR_UTILS_NS {
    TestExecutionResult RefTest::Run() {
        SR_TRACY_ZONE;

        static_assert(sizeof(SR_HTYPES_NS::Ref<RefAutoTests::SharedObject>) == sizeof(void*) * 2);
        static_assert(sizeof(SR_HTYPES_NS::WeakRef<RefAutoTests::SharedObject>) == sizeof(void*) * 2);
        static_assert(sizeof(SR_HTYPES_NS::RefControlBlock) <= 32);
        static_assert(sizeof(SR_HTYPES_NS::RefObjectBase) == sizeof(void*));

        m_success = true;

        const uint64_t blocksBefore = SR_HTYPES_NS::RefControlBlock::GetAliveCount();

        TestBasics();
        TestExternalOwnership();
        TestResurrection();
        TestWeakOutlivesStrong();
        TestNonIntrusiveCasts();
        TestDirectDelete();
        TestDestroyCascade();
        TestLock();
        TestPool();
        TestThreads();

        const uint64_t blocksAfter = SR_HTYPES_NS::RefControlBlock::GetAliveCount();
        if (blocksAfter != blocksBefore) {
            SR_ERROR("RefTest::Run() : control blocks before: {}, after: {}", blocksBefore, blocksAfter);
            if (blocksAfter > blocksBefore) {
                SR_ERROR("RefTest::Run() : blocks count increased, memory leak detected!");
            }
            else {
                SR_ERROR("RefTest::Run() : blocks count decreased, memory corruption detected!");
            }
            SR_HTYPES_NS::RefControlBlock::CheckMemoryLeaks();
            return TestExecutionResult::Fatal;
        }

        return m_success ? TestExecutionResult::Success : TestExecutionResult::Error;
    }

    void RefTest::Check(bool condition, SR_UTILS_NS::StringView message) {
        if (!condition) {
            SR_ERROR("RefTest::Check() : {}", message);
            m_success = false;
        }
    }

    void RefTest::TestBasics() {
        RefAutoTests::SharedObject::destroyedCount = 0;

        {
            SR_HTYPES_NS::Ref<RefAutoTests::SharedObject> pObject = new RefAutoTests::SharedObject();
            SR_HTYPES_NS::Ref<RefAutoTests::SharedObject> pCopy = pObject;
            SR_HTYPES_NS::Ref<RefAutoTests::SharedObject> pFromRaw = pCopy.Get();
            SR_HTYPES_NS::Ref<RefAutoTests::SharedObject> pThis = pCopy.GetThis();
            SR_HTYPES_NS::Ref<RefAutoTests::SharedObject> pMoved = std::move(pCopy);

            Check(!pCopy && pCopy == nullptr, "moved-from reference must be empty");
            Check(pObject.GetStrongCount() == 4, "strong count must be 4");
            Check(pObject == pMoved && pObject == pThis && pObject == pFromRaw, "references must point to the same object");

            pObject = pObject;
            Check(pObject.GetStrongCount() == 4, "self assignment must not change the strong count");

            pObject = pObject.Get();
            Check(pObject.GetStrongCount() == 4, "assignment of the same raw pointer must not change the strong count");
        }
        Check(RefAutoTests::SharedObject::destroyedCount == 1, "shared object must be destroyed once by the last reference");

        {
            auto&& pObject = RefAutoTests::SharedObject::MakeShared();
            auto&& fn = [pCopy = pObject.GetThis()]() { };
            SR_HTYPES_NS::Function<void()> function = [pCopy = pObject.GetThis()]() { };
            Check(pObject.GetStrongCount() == 3, "lambda captures must hold references");
        }
        Check(RefAutoTests::SharedObject::destroyedCount == 2, "MakeShared object must be destroyed");

        {
            SR_HTYPES_NS::Ref<int32_t> pInt = new int32_t(5);
            SR_HTYPES_NS::Ref<int32_t> pCopy = pInt;
            Check(*pCopy == 5, "non-intrusive reference must point to the value");
            pCopy.AutoFree();
            Check(!pInt, "AutoFree must invalidate other references of a non-intrusive object");
        }

        {
            SR_UTILS_NS::Vector<SR_HTYPES_NS::Ref<RefAutoTests::SharedObject>> objects;
            objects.emplace_back(new RefAutoTests::SharedObject());
            objects.emplace_back(new RefAutoTests::SharedObject());
            for (auto&& pObject : objects) {
                pObject.AutoFree();
            }
            auto&& newObjects = SR_UTILS_NS::Vector<SR_HTYPES_NS::Ref<RefAutoTests::SharedObject>>({ new RefAutoTests::SharedObject() });
            objects = newObjects;
            objects.emplace_back(new RefAutoTests::SharedObject());
        }
        Check(RefAutoTests::SharedObject::destroyedCount == 6, "objects in vectors must be destroyed once");
    }

    void RefTest::TestExternalOwnership() {
        RefAutoTests::ExternalObject::destroyedCount = 0;

        {
            SR_HTYPES_NS::Ref<RefAutoTests::ExternalObject> pObject = new RefAutoTests::ExternalObject();
            pObject.AutoFree();
            pObject = new RefAutoTests::ExternalObject();
            pObject.AutoFree();
        }
        Check(RefAutoTests::ExternalObject::destroyedCount == 2, "AutoFree must destroy external objects");

        {
            SR_HTYPES_NS::Ref<RefAutoTests::ExternalObjectDerived> pDerived;
            {
                SR_HTYPES_NS::Ref<RefAutoTests::ExternalObject> pObject = new RefAutoTests::ExternalObjectDerived();
                pObject.AutoFree();
                pDerived = SR_UTILS_NS::DynamicPointerCast<RefAutoTests::ExternalObjectDerived>(pObject);
            }
            Check(!pDerived, "cast of a freed object must be empty");
        }

        {
            auto&& pObject = RefAutoTests::ExternalObject::MakeShared();
            SR_HTYPES_NS::Ref<RefAutoTests::ExternalObject> pCopy = pObject;
            SR_HTYPES_NS::Ref<RefAutoTests::ExternalObject> pCopy2 = pObject;

            Check(pCopy.AutoFree(), "AutoFree of a valid object must succeed");
            Check(!pCopy, "AutoFree must reset the handle");
            Check(!pObject && !pCopy2, "AutoFree must invalidate other references");
            Check(!pCopy2.AutoFree(), "AutoFree of a freed object must fail");

            SR_HTYPES_NS::Ref<RefAutoTests::ExternalObject> pCopy3 = pObject;
            Check(!pCopy3, "copy of a freed reference must be invalid");
        }
        Check(RefAutoTests::ExternalObject::destroyedCount == 4, "external objects must be destroyed exactly once");

        {
            SR_HTYPES_NS::Ref<RefAutoTests::ExternalObject> pObject = new RefAutoTests::ExternalObject();
            struct Holder {
                SR_HTYPES_NS::Ref<RefAutoTests::ExternalObject> pObject;
                ~Holder() {
                    pObject.AutoFree();
                }
            } holder;
            holder.pObject = pObject;
            pObject = nullptr;
        }
        Check(RefAutoTests::ExternalObject::destroyedCount == 5, "holder must free the object");

        {
            SR_HTYPES_NS::Ref<RefAutoTests::ExternalObject> pObject = new RefAutoTests::ExternalObject();
            SR_HTYPES_NS::Ref<RefAutoTests::ExternalObject> pCopy = pObject;
            bool isValidInside = false;
            static bool* pIsValidInside = nullptr;
            static SR_HTYPES_NS::Ref<RefAutoTests::ExternalObject>* pObserver = nullptr;
            pIsValidInside = &isValidInside;
            pObserver = &pCopy;
            pObject.AutoFree([](RefAutoTests::ExternalObject*, SR_HTYPES_NS::RefControlBlock* pControl) {
                *pIsValidInside = static_cast<bool>(*pObserver);
                pControl->DeleteObject();
            });
            Check(isValidInside, "references must stay valid while AutoFree destroys the object");
            Check(!pCopy, "references must be invalid after AutoFree");
        }
        Check(RefAutoTests::ExternalObject::destroyedCount == 6, "AutoFree with a functor must destroy the object");

        {
            SR_HTYPES_NS::Ref<RefAutoTests::ExternalObject> pObject = new RefAutoTests::ExternalObject();
            SR_HTYPES_NS::Ref<RefAutoTests::ExternalObject> pCopy = pObject;
            static bool isDeletedTwice = false;
            pObject.AutoFree([](RefAutoTests::ExternalObject* pData, SR_HTYPES_NS::RefControlBlock* pControl) {
                pData->DestroySelf();
                isDeletedTwice = pControl->DeleteObject();
            });
            Check(!isDeletedTwice, "DeleteObject after the object destroyed itself must not delete it again");
            Check(!pCopy, "object destroyed by itself inside AutoFree must be invalid");
        }
        Check(RefAutoTests::ExternalObject::destroyedCount == 7, "object destroyed by itself inside AutoFree must be deleted exactly once");

        {
            SR_HTYPES_NS::Ref<RefAutoTests::ExternalObject> pObject = new RefAutoTests::ExternalObject();
            pObject->DestroySelf();
            Check(!pObject, "object destroyed by itself must be invalid");
        }
        Check(RefAutoTests::ExternalObject::destroyedCount == 8, "object destroyed by itself must be deleted once");
    }

    void RefTest::TestResurrection() {
        RefAutoTests::ExternalObject::destroyedCount = 0;

        SR_HTYPES_NS::Ref<RefAutoTests::ExternalObject> pObject = new RefAutoTests::ExternalObject();
        SR_HTYPES_NS::Ref<RefAutoTests::ExternalObject> pDangling = pObject;
        pObject.AutoFree();

        SR_HTYPES_NS::Ref<RefAutoTests::ExternalObject> pAssigned;
        pAssigned = pDangling;

        Check(!pAssigned && !pDangling, "copy assignment must not resurrect a freed object");
        Check(RefAutoTests::ExternalObject::destroyedCount == 1, "freed object must be destroyed once");
    }

    void RefTest::TestWeakOutlivesStrong() {
        RefAutoTests::SharedObject::destroyedCount = 0;

        const uint64_t blocksBefore = SR_HTYPES_NS::RefControlBlock::GetAliveCount();

        SR_HTYPES_NS::WeakRef<RefAutoTests::SharedObject> pWeak;
        {
            SR_HTYPES_NS::Ref<RefAutoTests::SharedObject> pObject = new RefAutoTests::SharedObject();
            pWeak = pObject;
            Check(static_cast<bool>(pWeak.Lock()), "weak reference of a living object must lock");
        }

        Check(RefAutoTests::SharedObject::destroyedCount == 1, "object must be destroyed with the last strong reference");
        Check(!pWeak && pWeak.IsExpired(), "weak reference must expire");
        Check(!pWeak.Lock(), "expired weak reference must not lock");
        Check(SR_HTYPES_NS::RefControlBlock::GetAliveCount() == blocksBefore + 1, "block must live while weak references exist");

        pWeak.Reset();
        Check(SR_HTYPES_NS::RefControlBlock::GetAliveCount() == blocksBefore, "block must be freed with the last weak reference");
    }

    void RefTest::TestNonIntrusiveCasts() {
        RefAutoTests::PlainBase::destroyedCount = 0;

        {
            SR_HTYPES_NS::Ref<RefAutoTests::PlainBase> pBase;
            {
                SR_HTYPES_NS::Ref<RefAutoTests::PlainDerived> pDerived = new RefAutoTests::PlainDerived();
                pBase = pDerived;

                auto&& pStatic = pDerived.StaticCast<RefAutoTests::PlainBase>();
                auto&& pBack = SR_UTILS_NS::DynamicPointerCast<RefAutoTests::PlainDerived>(pBase);

                Check(pBack.Get() == pDerived.Get(), "dynamic cast must restore the same object");
                Check(pBase.GetControlBlock() == pDerived.GetControlBlock(), "casts must share the control block");
                Check(pStatic.GetControlBlock() == pDerived.GetControlBlock(), "static cast must share the control block");
                Check(pBase->baseValue == 1 && pBack->otherValue == 2, "casted pointers must be adjusted");
                Check(pDerived.GetStrongCount() == 4, "casts must hold strong references");
            }
            Check(RefAutoTests::PlainBase::destroyedCount == 0, "object must live while a casted reference exists");
        }
        Check(RefAutoTests::PlainBase::destroyedCount == 1, "object must be destroyed once through a base reference");
    }

    void RefTest::TestDirectDelete() {
        RefAutoTests::ExternalObject::destroyedCount = 0;
        RefAutoTests::SharedObject::destroyedCount = 0;

        {
            auto&& pRaw = new RefAutoTests::ExternalObject();
            SR_HTYPES_NS::Ref<RefAutoTests::ExternalObject> pObject = pRaw;
            SR_HTYPES_NS::WeakRef<RefAutoTests::ExternalObject> pWeak = pObject;

            delete pRaw;

            Check(!pObject && !pWeak, "direct delete must invalidate references");
            Check(!pObject.AutoFree(), "AutoFree after a direct delete must fail");
        }
        Check(RefAutoTests::ExternalObject::destroyedCount == 1, "directly deleted object must be destroyed once");

        delete new RefAutoTests::SharedObject();
        Check(RefAutoTests::SharedObject::destroyedCount == 1, "never referenced object must be deletable directly");
    }

    void RefTest::TestDestroyCascade() {
        RefAutoTests::SharedObject::destroyedCount = 0;

        RefAutoTests::SharedObject::previousAliveOnDestroy = true;

        {
            SR_HTYPES_NS::Ref<RefAutoTests::SharedObject> pFirst = new RefAutoTests::SharedObject();
            pFirst->pNext = new RefAutoTests::SharedObject();
            pFirst->pNext->pPrevious = pFirst;
        }

        Check(RefAutoTests::SharedObject::destroyedCount == 2, "destroying an object must release the objects it owns");
        Check(!RefAutoTests::SharedObject::previousAliveOnDestroy, "weak reference to an object being destroyed must be invalid");

        {
            SR_HTYPES_NS::Ref<RefAutoTests::SharedObject> pFirst = new RefAutoTests::SharedObject();
            pFirst->pNext = pFirst;
            pFirst->pNext.Reset();
        }
        Check(RefAutoTests::SharedObject::destroyedCount == 3, "a self reference released by the object must not leak");
    }

    void RefTest::TestLock() {
        RefAutoTests::ExternalObject::destroyedCount = 0;

        auto&& pRaw = new RefAutoTests::ExternalObject();
        SR_HTYPES_NS::WeakRef<RefAutoTests::ExternalObject> pWeak = pRaw;

        {
            auto&& pLocked = pWeak.Lock();
            Check(static_cast<bool>(pLocked), "external object without strong references must lock while alive");
            pLocked.AutoFree();
        }

        Check(!pWeak.Lock(), "freed external object must not lock");
        Check(RefAutoTests::ExternalObject::destroyedCount == 1, "locked object must be destroyed once");
    }

    void RefTest::TestPool() {
        RefAutoTests::PooledObject::destroyedCount = 0;

        auto&& pool = RefAutoTests::PooledObject::GetRefPool();
        const SR_UTILS_NS::SizeType aliveBefore = pool.GetAliveCount();

        void* pFirstAddress = nullptr;
        SR_HTYPES_NS::WeakRef<RefAutoTests::PooledObject> pWeak;

        {
            SR_UTILS_NS::Vector<SR_HTYPES_NS::Ref<RefAutoTests::PooledObject>> objects;
            for (int32_t i = 0; i < 10; ++i) {
                objects.emplace_back(SRNew<RefAutoTests::PooledObject>(i));
            }

            Check(pool.GetCapacity() >= 12, "pool must grow by chunks");
            Check(pool.GetAliveCount() == aliveBefore + 10, "pool must count living slots");

            for (int32_t i = 0; i < 10; ++i) {
                Check(objects[i]->value == i, "pooled object must be constructed with its arguments");

                auto&& pBlock = reinterpret_cast<const uint8_t*>(objects[i].GetControlBlock());
                auto&& pObject = reinterpret_cast<const uint8_t*>(objects[i].Get());
                Check(pObject > pBlock && pObject - pBlock <= 64, "pooled object must be placed next to its control block");
            }

            pFirstAddress = objects[0].GetRawPtr();
            pWeak = objects[0];
        }

        Check(RefAutoTests::PooledObject::destroyedCount == 10, "pooled objects must be destroyed by the last reference");
        Check(pool.GetAliveCount() == aliveBefore + 1, "slot must be kept while a weak reference exists");
        Check(!pWeak, "weak reference to a destroyed pooled object must be invalid");

        {
            SR_HTYPES_NS::Ref<RefAutoTests::PooledObject> pObject = SRNew<RefAutoTests::PooledObject>(42);
            Check(pObject.GetRawPtr() != pFirstAddress, "slot with a weak reference must not be reused");
        }

        pWeak.Reset();
        Check(pool.GetAliveCount() == aliveBefore, "slot must be released with the last weak reference");

        auto&& pRaw = SRNew<RefAutoTests::PooledObject>(7);
        SRDelete(pRaw);
        Check(pool.GetAliveCount() == aliveBefore, "SRDelete must return the slot to the pool");
        Check(RefAutoTests::PooledObject::destroyedCount == 12, "pooled objects must be destroyed exactly once");
    }

    void RefTest::TestThreads() {
    #ifdef SR_THREADS_ALLOWED
        static constexpr uint32_t ThreadsCount = 4;
        static constexpr uint32_t Iterations = 100000;

        RefAutoTests::SharedObject::destroyedCount = 0;

        SR_HTYPES_NS::Ref<RefAutoTests::SharedObject> pObject = new RefAutoTests::SharedObject();
        SR_HTYPES_NS::WeakRef<RefAutoTests::SharedObject> pWeak = pObject;

        std::array<SR_HTYPES_NS::Thread::Ptr, ThreadsCount> threads = { };
        for (auto&& pThread : threads) {
            /// captured by pointer: copies in the thread body would be released only together with the thread
            SR_HTYPES_NS::Thread::Factory::Instance().Create(pThread, "Ref autotest", [pShared = &pObject, pSharedWeak = &pWeak]() -> bool {
                for (uint32_t i = 0; i < Iterations; ++i) {
                    SR_HTYPES_NS::Ref<RefAutoTests::SharedObject> pCopy = *pShared;
                    SR_HTYPES_NS::Ref<RefAutoTests::SharedObject> pLocked = pSharedWeak->Lock();
                    SR_HTYPES_NS::WeakRef<RefAutoTests::SharedObject> pWeakCopy = *pSharedWeak;
                }
                return false;
            });
        }

        for (auto&& pThread : threads) {
            pThread->Join();
            pThread->Free();
        }

        Check(pObject.GetStrongCount() == 1, "strong count must be restored after concurrent copies");
        Check(RefAutoTests::SharedObject::destroyedCount == 0, "object must stay alive during concurrent copies");

        pObject.Reset();
        Check(RefAutoTests::SharedObject::destroyedCount == 1, "object must be destroyed once after concurrent copies");
        Check(!pWeak.Lock(), "weak reference must not lock after destruction");
    #endif
    }
}
