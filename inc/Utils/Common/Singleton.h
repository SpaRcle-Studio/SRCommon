//
// Created by Monika on 28.09.2021.
//

#if !defined(SR_ENGINE_SINGLETON_H) && defined(SR_ENGINE_COMMON_PCH_FOR_BASE_CODE)
#define SR_ENGINE_SINGLETON_H

#include <Utils/Common/NonCopyable.h>
#include <Utils/Common/AssertFwd.h>
#include <Utils/Types/SafePtrLockGuard.h>
#include <Utils/Types/FlatHashMap.h>
#include <Utils/Types/Map.h>

#define SR_REGISTER_SINGLETON(className)                                                                                \
    private:                                                                                                            \
        friend class SR_UTILS_NS::Singleton<className>;                                                                 \
        static uint64_t GetStaticSingletonHashName() {                                                                  \
            static uint64_t staticName = SR_UTILS_NS::SingletonManager::GetOrAddSingletonHashName(#className);          \
            return staticName;                                                                                          \
        }                                                                                                               \
        uint64_t GetSingletonHashName() const noexcept final { return GetStaticSingletonHashName(); };                  \

namespace SR_UTILS_NS {
    class SRClass;
    class SingletonManager;
    template<typename T> class Singleton;

    class SR_COMMON_DLL_API SingletonBase : public NonCopyable  {
        friend class SingletonManager;
    public:
        ~SingletonBase() override;

    protected:
        SingletonBase();

    protected:
        virtual uint64_t GetSingletonHashName() const noexcept = 0;
        virtual void OnSingletonDestroy();
        virtual void InitSingleton();
        virtual bool IsSingletonCanBeDestroyed() const;

    protected:
        mutable std::recursive_mutex m_mutex;

    };

    class SR_COMMON_DLL_API SingletonManager : public NonCopyable {
    public:
        void* GetSingleton(uint64_t hashName) noexcept;
        SRClass* GetSingletonMeta(uint64_t hashName) noexcept;
        std::recursive_mutex& GetCreationMutex(uint64_t hashName);
        void DestroyAll();
        void Remove(uint64_t hashName);

        template<typename T> void Register(Singleton<T>* pSingleton);

        SR_NODISCARD static uint64_t GetOrAddSingletonHashName(const char* name);

    private:
        void RegisterInternal(uint64_t hashName, void* pSingleton, SingletonBase* pSingletonBase);

    private:
        struct SingletonInfo {
            uint64_t hashName = 0;
            void* pSingleton = nullptr;
            SRClass* pMeta = nullptr;
            SingletonBase* pSingletonBase = nullptr;
        };
        SR_HTYPES_NS::FlatHashMap<uint64_t, SingletonInfo> m_singletons;
        mutable std::recursive_mutex m_mutex;
        Map<uint64_t, std::recursive_mutex> m_creationMutexes;

    };

    SR_COMMON_DLL_API SingletonManager* GetSingletonManager() noexcept;

    template<typename T> class Singleton : public SingletonBase {
    protected:
        Singleton();
        ~Singleton() override = default;

    public:
        SR_MAYBE_UNUSED static T& Instance() noexcept;

        SR_MAYBE_UNUSED SR_NODISCARD static SR_HTYPES_NS::SingletonRecursiveLockGuard<Singleton<T>*> ScopeLockSingleton();
        SR_MAYBE_UNUSED static bool IsSingletonInitialized() noexcept;
        SR_MAYBE_UNUSED static void DestroySingleton();
        SR_MAYBE_UNUSED static void LockSingleton() noexcept;
        SR_MAYBE_UNUSED static void UnlockSingleton() noexcept;
        SR_MAYBE_UNUSED static std::recursive_mutex& GetMutex() noexcept;

    private:
        static Singleton<T>* GetSingleton() noexcept;

        std::atomic<bool> m_isSingletonInitialized = false;

    };

    template<typename T> constexpr bool IsSingletonClassV = std::is_base_of_v<SingletonBase, T> && !std::is_abstract_v<T>;

    template<typename T> SRClass* GetSingletonClassInstance() noexcept {
        if constexpr (IsSingletonClassV<T>) {
            return &T::Instance();
        }
        else {
            return nullptr;
        }
    }

    /// =============================================== Implementation =================================================

    template<typename T> Singleton<T> *Singleton<T>::GetSingleton() noexcept {
        void* p = GetSingletonManager()->GetSingleton(T::GetStaticSingletonHashName());
        return reinterpret_cast<Singleton<T>*>(p);
    }

    template<typename T> std::recursive_mutex &Singleton<T>::GetMutex() noexcept {
        return Instance().m_mutex;
    }

    template<typename T> void Singleton<T>::UnlockSingleton() noexcept {
        if (auto&& pSingleton = GetSingleton()) {
            pSingleton->m_mutex.unlock();
        }
        else {
            SRHalt("Singleton isn't initialized!");
        }
    }

    template<typename T> void Singleton<T>::LockSingleton() noexcept {
        GetMutex().lock();
    }

    template<typename T> T &Singleton<T>::Instance() noexcept {
        auto&& pSingleton = GetSingleton();

        if (!pSingleton || !pSingleton->m_isSingletonInitialized.load(std::memory_order_acquire)) {
            std::lock_guard lock(GetSingletonManager()->GetCreationMutex(T::GetStaticSingletonHashName()));

            pSingleton = GetSingleton();

            if (!pSingleton) {
                pSingleton = new T();
                GetSingletonManager()->Register<T>(pSingleton);
                pSingleton->InitSingleton();
                pSingleton->m_isSingletonInitialized.store(true, std::memory_order_release);
                return *static_cast<T*>(pSingleton);
            }
        }

        return *static_cast<T*>(pSingleton);
    }

    template<typename T> void Singleton<T>::DestroySingleton() {
        if (auto&& pSingleton = GetSingleton()) {
            if (!pSingleton->IsSingletonCanBeDestroyed()) {
                return;
            }

            pSingleton->OnSingletonDestroy();
            GetSingletonManager()->Remove(T::GetStaticSingletonHashName());
            delete pSingleton;
        }
    }

    template<typename T> bool Singleton<T>::IsSingletonInitialized() noexcept {
        return GetSingleton();
    }

    template<typename T>
    Types::SingletonRecursiveLockGuard<Singleton<T> *> Singleton<T>::ScopeLockSingleton() {
        return SR_HTYPES_NS::SingletonRecursiveLockGuard<Singleton<T>*>(&Instance());
    }

    template<typename T> Singleton<T>::Singleton()
        : SingletonBase()
    {
        if (GetSingleton()) {
            SRHalt("Singleton already exists!");
        }
    }

    template<typename T> void SingletonManager::Register(Singleton<T>* pSingleton) {
        std::lock_guard lock(m_mutex);
        RegisterInternal(pSingleton->GetSingletonHashName(), (void*)pSingleton, dynamic_cast<SingletonBase*>(pSingleton));
    }
}

#endif //SR_ENGINE_SINGLETON_H
