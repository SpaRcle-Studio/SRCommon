//
// Created by Monika on 22.02.2026
//

#include <Utils/TaskManager/TaskManager.h>
#include <Utils/Platform/Platform.h>
#include <Utils/Profile/TracyContext.h>

namespace SR_UTILS_NS {
    Task::Task(TaskFn fn, bool createThread, TaskPriority priority)
        : m_createThread(createThread)
        , m_id(SR_UINT64_MAX)
        , m_function(std::move(fn))
        , m_state(new std::atomic<State>())
        , m_thread(nullptr)
        , m_priority(priority)
    {
    #ifndef SR_THREADS_ALLOWED
        m_createThread = false;
    #endif
        m_state->store(State::Waiting);
    }

    Task::~Task() {
        SRAssert(!m_state || (m_state->load() == State::Completed || m_state->load() == State::Failed || m_state->load() == State::Stopped));
        SRAssert(!m_thread || !m_thread->Joinable());

        if (m_thread) {
            if (m_thread->Joinable()) {
                m_thread->Detach();
            }

            m_thread->Free();
            m_thread = nullptr;
        }

        if (m_state) {
            delete m_state;
        }
    }

    bool Task::Stop() {
        const bool isThreadValid = !m_createThread || (m_thread && m_thread->Joinable());
        const bool isStatusValid = m_state->load() == State::Launched || m_state->load() == State::Waiting;
        if (!isStatusValid || !isThreadValid) {
            SRAssert(false);
            return false;
        }

        if (m_thread) {
            m_thread->Detach();
            m_thread->Free();
            m_thread = nullptr;
        }

        m_state->store(State::Stopped);

        return true;
    }

    bool Task::Run() {
        if (!m_function || (m_thread && m_thread->Joinable())) {
            SRHalt("Task::Run() : task is already running or completed!");
            return false;
        }

        State expectedState = State::Waiting;
        if (!m_state->compare_exchange_strong(expectedState, State::Launched)) {
            return false;
        }

        if (m_createThread) {
            SR_HTYPES_NS::Thread::Factory::Instance().Create(m_thread, "Task", m_function, m_state);
        }
        else {
            m_function(m_state);
        }

        return true;
    }

    bool Task::IsCompleted() const {
        const State state = m_state->load();
        return (state == State::Completed || state == State::Failed || state == State::Stopped) && (!m_thread || !m_thread->Joinable());
    }

    Task::State Task::GetResult() const {
        return m_state->load();
    }

    uint64_t Task::GetId() const {
        return m_id;
    }

    TaskPriority Task::GetPriority() const {
        return m_priority;
    }

    Task::State Task::GetState() const {
        return m_state->load();
    }

    bool Task::IsWaiting() const {
        return m_state->load() == State::Waiting;
    }

    bool Task::IsStopped() const {
        return m_state->load() == State::Stopped;
    }

    bool Task::IsLaunched() const {
        return m_state->load() == State::Launched;
    }

    void Task::SetId(uint64_t id) {
        m_id = id;
    }

    void Task::SetDescription(StringView description) {
        m_description = description;
    }

    StringView Task::GetDescription() const {
        return m_description;
    }

    TaskManager::~TaskManager() {
        if (!m_tasks.empty() || !m_ids.empty()) {
            SRAssert(false);

            for (const Task::Ptr& pTask : m_tasks) {
                pTask->Stop();
            }
        }

        if (!m_nextFrameTasks.empty()) {
            SRHalt("TaskManager::~TaskManager() : not all next frame tasks completed!");
        }

        m_tasks.clear();
        m_ids.clear();

        SRAssert(m_threads.empty());
    }

    uint64_t TaskManager::GetUniqueId() const {
        static std::atomic<uint64_t> idCounter = 0;
        return ++idCounter;
    }

    void TaskManager::InitSingleton() {
        if (m_isRun.load()) {
            SR_ERROR("TaskManager::InitSingleton() : task manager is already ran!");
            return;
        }

        m_isRun.store(true);
        m_isInited.store(false);

        uint32_t threadCount = 1;
    #ifdef SR_THREADS_ALLOWED
        const uint32_t coreCount = std::thread::hardware_concurrency();
        threadCount = coreCount > 2 ? SR_CLAMP(coreCount / 2, SR_MIN(coreCount - 2, 4u), 8u) : 1;
    #endif

        SR_INFO("TaskManager::InitSingleton() : run {} task manager threads...", threadCount);

        for (uint32_t threadIndex = 0; threadIndex < threadCount; ++threadIndex) {
            SR_HTYPES_NS::Thread::Ptr pThread = nullptr;
            auto&& threadName = "Task manager {}"_format(threadIndex);
            SR_HTYPES_NS::Thread::Factory::Instance().Create(pThread, threadName, [this, threadIndex]() -> bool {
                if (!m_isInited.load()) {
                    return true;
                }

                if (!m_isRun.load()) {
                    return false;
                }

                m_threads[threadIndex]->Synchronize();

                SR_TRACY_ZONE_N("TaskManager");

                /// до чтения списка задач: иначе задача, добавленная перед ожиданием, не разбудит поток
                const uint64_t revision = m_revision.load();

                bool isEmpty = false;
                {
                    SR_LOCK_GUARD;
                    isEmpty = m_tasks.empty();
                }

                if (isEmpty) {
                    SR_TRACY_ZONE_COLOR(0x000088);
                    WaitTasksChanged(revision, 250);
                    return true;
                }

                SR_TRACY_ZONE_COLOR(0x008800);

                TaskPriority highestPriority = TaskPriority::Unknown;
                Task::Ptr pTaskWithHighestPriority = nullptr;

                {
                    SR_LOCK_GUARD;
                    bool canRunDiscardable = threadIndex == 0;
                    for (auto&& pTask : m_tasks) {
                        if (pTask->GetPriority() == TaskPriority::Discardable && pTask->IsLaunched()) {
                            canRunDiscardable = false;
                            break;
                        }
                    }

                    if (!m_waitIds.empty()) {
                        for (auto&& id : m_waitIds) {
                            if (auto&& pIt = m_tasks.find_if([id](auto&& pTask) { return pTask->GetId() == id; }); pIt != m_tasks.end()) {
                                if ((*pIt)->IsWaiting() && !m_runningTasks.count((*pIt).get()) &&
                                    (canRunDiscardable || (*pIt)->GetPriority() != TaskPriority::Discardable)) {
                                    pTaskWithHighestPriority = *pIt;
                                }
                            }
                        }
                    }
                    if (!pTaskWithHighestPriority) {

                        for (auto&& pTask : m_tasks) {
                            if (pTask->IsWaiting() && pTask->GetPriority() > highestPriority && !m_delayedTasks.count(pTask.get()) &&
                                !m_runningTasks.count(pTask.get()) && (canRunDiscardable || pTask->GetPriority() != TaskPriority::Discardable)) {
                                highestPriority = pTask->GetPriority();
                            }
                        }

                        for (auto&& pTask : m_tasks) {
                            if (highestPriority != TaskPriority::Unknown && pTask->IsWaiting() && pTask->GetPriority() == highestPriority && !m_delayedTasks.count(pTask.get()) &&
                                !m_runningTasks.count(pTask.get()) && (canRunDiscardable || pTask->GetPriority() != TaskPriority::Discardable)) {
                                pTaskWithHighestPriority = pTask;
                                break;
                            }
                        }
                    }
                    if (pTaskWithHighestPriority) {
                        m_runningTasks.insert(pTaskWithHighestPriority.get());
                    }
                }

                if (pTaskWithHighestPriority) {
                    pTaskWithHighestPriority->Run();
                    SR_LOCK_GUARD;
                    m_runningTasks.erase(pTaskWithHighestPriority.get());
                    if (pTaskWithHighestPriority->IsCompleted()) {
                        m_delayedTasks.erase(pTaskWithHighestPriority.get());
                        m_results.insert(SR_UTILS_NS::MakePair(pTaskWithHighestPriority->GetId(), pTaskWithHighestPriority->GetResult()));
                        m_ids.erase(pTaskWithHighestPriority->GetId());
                        auto&& pIt = m_tasks.find_if([&pTaskWithHighestPriority](auto&& pTask) { return pTask == pTaskWithHighestPriority; });
                        if (pIt != m_tasks.end()) {
                            m_tasks.erase(pIt);
                        }
                        else if (!pTaskWithHighestPriority->IsStopped()) {
                            SRHalt("TaskManager::InitSingleton() : task is completed, but not found in the list of tasks!");
                        }
                        NotifyTasksChanged();
                    }
                    else {
                        m_delayedTasks.insert(pTaskWithHighestPriority.get());
                    }
                }
                else {
                    {
                        SR_LOCK_GUARD;
                        m_delayedTasks.clear();
                    }
                    WaitTasksChanged(revision, 5);
                }

                return true;
            });

            m_threads.emplace_back(pThread);

            if (!pThread->Joinable()) {
                SR_ERROR("TaskManager::InitSingleton() : failed to run a thread!");
            }
        }
        m_isInited.store(true);

        Singleton::InitSingleton();
    }

    void TaskManager::NotifyTasksChanged() {
    #ifdef SR_THREADS_ALLOWED
        {
            std::lock_guard lock(m_revisionMutex);
            ++m_revision;
        }
        m_revisionCondition.notify_all();
    #endif
    }

    void TaskManager::WaitTasksChanged(uint64_t revision, uint32_t timeoutMilliseconds) {
    #ifdef SR_THREADS_ALLOWED
        std::unique_lock lock(m_revisionMutex);
        m_revisionCondition.wait_for(lock, std::chrono::milliseconds(timeoutMilliseconds), [this, revision]() {
            return m_revision.load() != revision;
        });
    #else
        SR_UNUSED_VARIABLE(revision);
        SR_PLATFORM_NS::Sleep(timeoutMilliseconds);
    #endif
    }

    TaskManager::TaskId TaskManager::ExecuteAsync(const SR_HTYPES_NS::Function<void(Task::AtomicState&)>& function, TaskPriority priority) {
        SR_LOCK_GUARD;

        auto&& pTask = new Task([function](std::atomic<Task::State>* pState) {
            function(*pState);
            if (pState->load() != Task::State::Stopped && pState->load() != Task::State::Failed && pState->load() != Task::State::Waiting) {
                pState->store(Task::State::Completed);
            }
            return false;
        }, false, priority);

        const uint64_t uniqueId = GetUniqueId();
        pTask->SetId(uniqueId);
        m_ids.insert(uniqueId);
        m_tasks.emplace_back(pTask);
        NotifyTasksChanged();

        return uniqueId;
    }

    TaskManager::TaskId TaskManager::ExecuteParallel(const Function<void(Task::AtomicState&)> &function, TaskPriority priority) {
        SR_LOCK_GUARD;

        auto&& pTask = new Task([function](std::atomic<Task::State>* pState) {
            function(*pState);
            if (pState->load() != Task::State::Stopped && pState->load() != Task::State::Failed) {
                pState->store(Task::State::Completed);
            }
            return false;
        }, true, priority);

        const uint64_t uniqueId = GetUniqueId();
        pTask->SetId(uniqueId);
        m_ids.insert(uniqueId);
        m_tasks.emplace_back(pTask);
        NotifyTasksChanged();

        return uniqueId;
    }

    Task::State SR_UTILS_NS::TaskManager::GetResult(uint64_t taskId) const {
        SR_LOCK_GUARD;
        if (m_ids.count(taskId) == 1) {
            return Task::State::Launched;
        }

        return Task::State::Unknown;
    }

    void TaskManager::OnSingletonDestroy() {
        m_isRun = false;
        NotifyTasksChanged();

        SR_LOG("TaskManager::OnSingletonDestroy() : stopping task manager...");

        for (auto&& pThread : m_threads) {
            pThread->TryJoin();
            pThread->Free();
        }
        m_threads.clear();

        Singleton::OnSingletonDestroy();
    }

    bool TaskManager::IsActive(TaskManager::TaskId taskId) const {
        SR_TRACY_ZONE;
        SR_SCOPED_LOCK;
        return m_ids.count(taskId) == 1;
    }

    void TaskManager::Update() {
        SR_TRACY_ZONE;

        Task::Ptr pCriticalTask = nullptr;

        {
            SR_LOCK_GUARD;

            while (!m_nextFrameTasks.empty()) {
                m_nextFrameTasks.back()();
                m_nextFrameTasks.pop_back();
            }

            bool hasAnyLaunchedTask = false;

            for (auto&& pTask : m_tasks) {
                if (pTask->IsLaunched()) {
                    hasAnyLaunchedTask = true;
                    break;
                }
            }

            if (!hasAnyLaunchedTask) {
                return;
            }

            for (auto pIt = m_tasks.begin(); pIt != m_tasks.end();) {
                auto&& pTask = *pIt;

                TaskPriority priority = pTask->GetPriority();
                if (priority == TaskPriority::Critical) {
                    if (pTask->IsLaunched()) {
                        return;
                    }

                    if (pTask->IsWaiting() && !m_runningTasks.count(pTask.get())) {
                        pCriticalTask = pTask;
                        m_tasks.erase(pIt);
                        break;
                    }
                }

                ++pIt;
            }
        }

        /// Если есть критическая задача и поток занят чем то менее важным,
        /// то выполняем её в главном потоке, так как она является самой важной задачей в данный момент.
        if (pCriticalTask) {
            SR_LOG("TaskManager::Update() : run critical task with id {} in main thread...", pCriticalTask->GetId());

            pCriticalTask->Run();
            if (pCriticalTask->IsCompleted()) {
                SR_LOCK_GUARD;
                m_results.insert(SR_UTILS_NS::MakePair(pCriticalTask->GetId(), pCriticalTask->GetResult()));
                m_ids.erase(pCriticalTask->GetId());
            }
            else {
                SR_LOCK_GUARD;
                m_tasks.emplace_back(pCriticalTask);
            }
        }
    }

    void TaskManager::WaitForIdle() {
        SR_TRACY_ZONE;
        for (;;) {
            Update();

            bool isIdle = true;

            {
                SR_LOCK_GUARD;
                for (auto&& pTask : m_tasks) {
                    if (!pTask->IsCompleted()) {
                        isIdle = false;
                        break;
                    }
                }
            }

            if (isIdle) {
                return;
            }

            SR_PLATFORM_NS::Sleep(5);
        }
    }

    void TaskManager::RemoveDiscardable() {
        SR_TRACY_ZONE;
        SR_LOCK_GUARD;

        for (auto pIt = m_tasks.begin(); pIt != m_tasks.end();) {
            auto&& pTask = *pIt;
            if (pTask->GetPriority() == TaskPriority::Discardable) {
                if (pTask->IsLaunched() || pTask->IsWaiting()) {
                    pTask->Stop();
                }

                SR_LOG("TaskManager::RemoveDiscardable() : remove discardable task with id {}...", pTask->GetId());
                m_delayedTasks.erase(pTask.get());
                m_ids.erase(pTask->GetId());
                pIt = m_tasks.erase(pIt);
            }
            else {
                ++pIt;
            }
        }
    }

    void TaskManager::Wait(TaskManager::TaskId taskId) {
        SR_TRACY_ZONE;

        if (!IsActive(taskId)) {
            return;
        }

    retry:
        bool isWaiting = false;
        if (SR_PLATFORM_NS::IsSupportThreads()) {
            SR_LOCK_GUARD;
            isWaiting = m_waitIds.count(taskId);
            if (!isWaiting) {
                m_waitIds.insert(taskId);
            }
        }
        if (isWaiting) {
            SR_PLATFORM_NS::Sleep(5);
            goto retry;
        }

        for (;;) {
            const uint64_t revision = m_revision.load();
            if (!IsActive(taskId)) {
                break;
            }
            if (SR_PLATFORM_NS::IsSupportThreads()) {
                SR_LOCK_GUARD;
                for (auto&& pTask : m_tasks) {
                    if (pTask->GetPriority() == TaskPriority::Discardable && pTask->IsLaunched()) {
                        /// discardable task may be very long, so we need to manually execute our task
                        auto&& pIt = m_tasks.find_if([taskId](auto&& pTask) { return pTask->GetId() == taskId; });
                        if (pIt != m_tasks.end() && (*pIt)->IsWaiting() && !m_runningTasks.count((*pIt).get()) &&
                            (*pIt)->GetPriority() != TaskPriority::Discardable) {
                            SR_LOG("TaskManager::Wait() : forced run task with id {} in main thread, because discardable task executing and locked the thread...", taskId);
                            (*pIt)->Run();
                            m_delayedTasks.erase((*pIt).get());
                            m_results.insert(SR_UTILS_NS::MakePair((*pIt)->GetId(), (*pIt)->GetResult()));
                            m_ids.erase((*pIt)->GetId());
                            m_tasks.erase(pIt);
                            m_waitIds.erase(taskId);
                            return;
                        }
                    }
                }
            }
            if (SR_PLATFORM_NS::IsSupportThreads()) {
                WaitTasksChanged(revision, 5);
            }
            else {
                SR_HTYPES_NS::Thread::Factory::Instance().ManuallyUpdateThreads();
            }
        }

        if (SR_PLATFORM_NS::IsSupportThreads()) {
            SR_LOCK_GUARD;
            if (!m_waitIds.erase(taskId)) {
                SRHalt("TaskManager::Wait() : id already was removed! Something went wrong...");
            }
        }
    }

    void TaskManager::ExecuteNextFrame(const Function<void()>& task) {
        SR_LOCK_GUARD;
        m_nextFrameTasks.emplace_back(task);
    }

    uint64_t TaskManager::GetActiveTasksCount() {
        SR_LOCK_GUARD;
        uint64_t count = 0;
        for (auto&& pTask : m_tasks) {
            if (!pTask->IsCompleted()) {
                ++count;
            }
        }
        return count;
    }

    void TaskManager::ForEachTask(const Function<void(Task&)>& callback) {
        SR_TRACY_ZONE;
        SR_LOCK_GUARD;
        for (auto&& pTask : m_tasks) {
            callback(*pTask);
        }
    }

    void TaskManager::SetDescription(TaskManager::TaskId taskId, StringView description) {
        SR_TRACY_ZONE;
        SR_LOCK_GUARD;
        if (auto&& pIt = m_tasks.find_if([taskId](auto&& pTask) { return pTask->GetId() == taskId; }); pIt != m_tasks.end()) {
            (*pIt)->SetDescription(description);
        }
    }
}
