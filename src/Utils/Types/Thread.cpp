//
// Created by Monika on 18.03.2022.
//

#include <Utils/Types/Thread.h>
#include <Utils/Platform/Platform.h>
#include <Utils/Profile/TracyContext.h>
#ifdef SR_EMSCRIPTEN
    #include <emscripten/emscripten.h>
#endif

namespace SR_HTYPES_NS {
    Thread::Factory::Factory()
        : Singleton<Factory>()
    { }

    Thread::Factory::~Factory() {
        DeInitialize();
    }

    Thread::~Thread() {
        if (Joinable()) {
            SRHalt("Thread::~Thread() : thread is joinable! Thread: {}", m_id);
            return;
        }

        /// a detached thread may still run its body, which lives in the impl
        if (!m_isDetached) {
            delete m_impl;
        }
    }

    Thread::Thread(Thread::ThreadId id)
        : m_id(id)
    {
    #ifdef SR_THREADS_ALLOWED
        GetImpl().thread = std::thread();
    #endif
    }

    Thread::Thread()
    #ifdef SR_THREADS_ALLOWE
        : Thread(std::thread())
    { }
    #else
    {
        GetImpl().isRan = false;
    }
    #endif

    void Thread::Sleep(uint64_t milliseconds) {
        SR_TRACY_ZONE;
        Platform::Sleep(milliseconds);
    }

    void Thread::SetPriority(ThreadPriority priority) {
    #ifdef SR_THREADS_ALLOWED
        Platform::SetThreadPriority(reinterpret_cast<void*>(GetImpl().thread.native_handle()), priority);
    #endif
    }

    bool Thread::TryJoin() {
        if (Joinable()) {
            Join();
            return true;
        }

        return false;
    }

    Thread::Ptr Thread::Factory::GetMainThread() {
        SR_TRACY_ZONE;
        SR_LOCK_GUARD;
        SRAssert2(m_main, "Main thread isn't initialized!");
        return m_main;
    }

    Thread::Ptr Thread::Factory::GetThisThread() {
        SR_SCOPED_LOCK;

        auto&& pThisThread = TryGetThisThread();
        if (pThisThread) {
            return pThisThread;
        }

    #ifdef SR_DEBUG
        SR_MAYBE_UNUSED String threads;
        for (auto&& [id, pThread] : m_threads) {
            threads += ("\tThread [" + String(id) + "]\n");
        }
        SRHalt("Thread::Factory::GetThisThread() : unknown thread!\n{}", threads);
    #endif

        return nullptr;
    }

    void Thread::Factory::Remove(Thread* pThread) {
        SR_SCOPED_LOCK;

        SRAssert2(pThread, "Thread::Factory::Remove() : thread is null!");
        SR_LOG("Thread::Free() : free \"{}\" (\"{}\") thread...", pThread->GetName(), pThread->GetId());

        if (pThread == m_main) {
            delete m_main;
            m_main = nullptr;
        }
        else {
            m_threads.erase(pThread->GetId());
        }
    }

    Thread::ThreadId Thread::GetId() const {
        std::lock_guard lock(GetImpl().mutex);
        return m_id;
    }

    StringView Thread::GetName() const {
        return m_name;
    }

    void Thread::Free() {
        Factory::Instance().Remove(this);
        delete this;
    }

    void Thread::Synchronize() {
        SR_TRACY_ZONE;
        std::lock_guard lock(GetImpl().mutex);

        auto&& pThread = Thread::Factory::Instance().GetThisThread();
        if (!pThread) {
            SRHalt("Thread::Synchronize() : unknown thread!");
            return;
        }

    #ifdef SR_THREADS_ALLOWED
        if (GetId() != pThread->GetId()) {
            SRHalt("Synchronization can only be performed by the owner thread!");
            return;
        }
    #endif

        if (GetImpl().nameChanged) {
            SR_TRACY_THREAD_NAME(m_name.c_str());
            GetImpl().nameChanged = false;
        }

        if (GetImpl().function) {
            GetImpl().executeResult = (*GetImpl().function)();
            GetImpl().function = nullptr;
        }
    }

    bool Thread::Execute(const SR_HTYPES_NS::Function<bool()>& function) const {
    #ifndef SR_THREADS_ALLOWED
        function();
        return true;
    #else
        if (GetId() == SR_UTILS_NS::GetThisThreadId()) {
            return function();
        }

        /// сначала дожидаемся предыдущей работы. Операция атомарная.
        while (GetImpl().function) {
            SR_TRACY_ZONE_N("Thread::Execute - wait previous");
            SR_NOOP;
        }

        /// синхронно записываем
        {
            std::lock_guard lock(GetImpl().mutex);
            GetImpl().function = &function;
        }

        /// будим поток-владелец, если он ждёт в WaitForExecute
        {
            std::lock_guard executeLock(GetImpl().executeMutex);
        }
        GetImpl().executeCondition.notify_one();

        /// синхронно ждем выволнения работы. Операция атомарная.
        while (GetImpl().function) {
            SR_TRACY_ZONE_N("Thread::Execute - wait");
            SR_NOOP;
        }

        return GetImpl().executeResult;
    #endif
    }

    void Thread::WaitForExecute(uint32_t timeoutMilliseconds) const {
    #ifdef SR_THREADS_ALLOWED
        SR_TRACY_ZONE;

        std::unique_lock lock(GetImpl().executeMutex);
        GetImpl().executeCondition.wait_for(lock, std::chrono::milliseconds(timeoutMilliseconds), [this]() {
            return GetImpl().function.load() != nullptr;
        });
    #else
        SR_UNUSED_VARIABLE(timeoutMilliseconds);
    #endif
    }

    void Thread::SetName(StringView name) {
        std::lock_guard lock(GetImpl().mutex);
        m_name = name;
        GetImpl().nameChanged = true;
    }

    bool Thread::HasId() const {
        std::lock_guard lock(GetImpl().mutex);

        if (m_id.empty()) {
            return false;
        }

        if (m_id == "0") {
            return false;
        }

        if (m_id == EmptyThreadId()) {
            return false;
        }

        return true;
    }

    void Thread::Detach() {
    #ifdef SR_THREADS_ALLOWED
        GetImpl().thread.detach();
    #endif
        m_isDetached = true;
    }

    void Thread::Join() {
    #ifdef SR_THREADS_ALLOWED
        GetImpl().thread.join();
    #endif
    }

    bool Thread::Joinable() const {
    #ifdef SR_THREADS_ALLOWED
        return GetImpl().thread.joinable();
    #else
        return true;
    #endif
    }

    Thread::ThreadId Thread::EmptyThreadId() {
        static const auto id = SR_UTILS_NS::StringAtom("[EMPTY]");
        return id;
    }

    ThreadImpl& Thread::GetImpl() const {
        if (!m_impl) {
            m_impl = new ThreadImpl();
        }
        return *m_impl;
    }

    void Thread::SetId(Thread::ThreadId id) {
        std::lock_guard lock(GetImpl().mutex);
        m_id = id;
    }

    uint32_t Thread::Factory::GetThreadsCount() {
        SR_SCOPED_LOCK;
        return m_threads.size();
    }

    void Thread::Factory::SetMainThread() {
        SR_LOCK_GUARD;

        SR_LOG("Thread::Factory::SetMainThread() : initializing main thread...");

        if (m_main) {
            delete m_main;
            m_main = nullptr;
        }

        m_main = new Thread(SR_UTILS_NS::GetThisThreadId());
        m_main->m_name = "Main thread";
        SR_TRACY_THREAD_NAME(m_main->m_name.c_str());

        SR_LOG("Thread::Factory::SetMainThread() : main thread id: \"{}\"", m_main->GetId());
    }

    void Thread::Factory::PrintThreads() {
        SR_LOCK_GUARD;

        if (m_threads.empty()) {
            return;
        }

        String log = "Thread::Factory::PrintThreads() : threads:\n";

        for (auto&& [id, pThread] : m_threads) {
            if (pThread == m_main) {
                log += "\tThread [Main]\n";
            }
            else if (!pThread->m_name.empty()) {
                log += "\tThread [" + String(id) + "] - " + pThread->m_name + "\n";
            }
            else {
                log += "\tThread [" + String(id) + "]\n";
            }
        }

        SR_SYSTEM_LOG(log);
    }

    Thread::Ptr Thread::Factory::TryGetThisThread() {
        SR_TRACY_ZONE;
        SR_LOCK_GUARD;

        auto&& threadId = SR_UTILS_NS::GetThisThreadId();

        if (auto&& pIt = m_threads.find(threadId); pIt != m_threads.end()) {
            return pIt->second;
        }

        auto&& pMain = GetMainThread();
        if (pMain && threadId == pMain->GetId()) {
            return pMain;
        }

        return nullptr;
    }

    void Thread::Factory::DeInitialize() {
        SR_LOCK_GUARD;
        SRAssert(m_threads.empty() && "Thread::Factory::~Factory() : not all threads were freed!");
        if (m_main) {
            delete m_main;
            m_main = nullptr;
        }
    }

    void Thread::Factory::ManuallyUpdateThreads() {
        SR_LOCK_GUARD;
    #ifdef SR_EMSCRIPTEN
        double_t budgetStart = emscripten_get_now();
    #endif

        for (auto&& [id, pThread] : m_threads) {
            if (!pThread || GetMainThread() == pThread) {
                continue;
            }

            if (auto&& executor = pThread->GetImpl().threadBody) {
                executor();
            #ifdef SR_EMSCRIPTEN
                if (emscripten_get_now() - budgetStart >= 4.0) {
                    emscripten_sleep(0);
                    budgetStart = emscripten_get_now();
                }
            #endif
            }
        }
    }
}

