//
// Created by Nikita on 16.11.2020.
//

#ifndef SR_ENGINE_COMMON_RESOURCE_MANAGER_H
#define SR_ENGINE_COMMON_RESOURCE_MANAGER_H

#include <Utils/Types/Thread.h>
#include <Utils/Common/Singleton.h>
#include <Utils/Resources/IResource.h>
#include <Utils/Resources/FileSystemWatcher.h>
#include <Utils/Profile/TracyContext.h>

namespace SR_UTILS_NS {
    class IResourceReloader;
    class FileWatcher;

    /// @noCopyable @noMovable
    class SR_COMMON_DLL_API ResourceManager final : public Singleton<ResourceManager>, public SRClass {
        SR_REGISTER_SINGLETON(ResourceManager)
        SR_CLASS()
        using Hash = uint64_t;
        using ResourceLoaderFn = SR_HTYPES_NS::Function<IResource::Ptr(const StringAtom&)>;
    public:
        using ResourcesTypes = SR_HTYPES_NS::FlatHashMap<SR_UTILS_NS::StringAtom, ResourceType*>;
        static const uint64_t ResourceLifeTime;

    public:
        SR_NODISCARD bool IsInitialized() const { return m_isInit; }
        SR_NODISCARD bool IsLastResource(const IResource::Ptr& pResource);
        SR_NODISCARD bool InitCache();
        SR_NODISCARD bool IsUsePointStackTraceProfilingEnabled() const { return m_usePointStackTraceProfiling; }
        SR_NODISCARD FileSystemWatcher::Ptr GetFileSystemWatcher() const { return m_fileSystemWatcher; }
        SR_NODISCARD IResourceReloader* GetDefaultReloader() const { return m_defaultReloader.Get(); }
        SR_NODISCARD bool HasDirtyResources() const { return m_hasDirtyResources; }
        /// ReloadAll ждёт перезагрузки и там, где перезагрузка по изменению файлов выключена: до неё GC не работает
        SR_NODISCARD bool HasRequestedReload() const { return m_hasRequestedReload; }

        /// @method @evaluate
        SR_NODISCARD Path GetResPath() const;
        /// @method @evaluate
        SR_NODISCARD Path GetCachePath() const;
        /// @method @evaluate
        SR_NODISCARD const Path& GetResPathRef() const;
        /// @method @evaluate
        SR_NODISCARD const Path& GetCachePathRef() const;

        SR_NODISCARD IResource::Ptr Find(StringAtom id, StringAtom typeName, const IResourceVariant* pVariant) const;
        SR_NODISCARD IResource::Ptr FindAnyType(StringAtom id, const IResourceVariant* pVariant) const;
        SR_NODISCARD IResource::Ptr LoadResource(StringAtom id, StringAtom typeName, const IResourceVariant* pVariant = nullptr);
        SR_NODISCARD IResource::Ptr LoadResource(const Path& path, StringAtom typeName, const IResourceVariant* pVariant = nullptr);

        template<typename T> SR_NODISCARD SR_HTYPES_NS::Ref<T> Find(StringAtom id, const IResourceVariant* pVariant);
        template<typename T> SR_NODISCARD SR_HTYPES_NS::Ref<T> Find(const Path& path, const IResourceVariant* pVariant);

        void ReloadResource(const IResource::Ptr& pResource);
        void ReloadResource(StringAtom id, StringAtom typeName);
        void ReloadAll(StringAtom typeName);

        void Execute(const SR_HTYPES_NS::Function<void()>& fun);
        void InspectResources(const SR_HTYPES_NS::Function<void(ResourcesTypes&)>& callback);

        /** \warning Call only from IResource parents \brief Register resource in resource manager */
        void RegisterResource(const IResource::Ptr& pResource);

        /** \warning Call only from IResource parents \brief Register resource to destroy in resource manager */
        bool Destroy(const IResource::Ptr& pResource);

        bool ReviveResource(const IResource::Ptr& pResource);

    public:
        void Update(bool force);

        bool Initialize();
        void DeInitialize();

        /// Проверить хэши ресурсов и перезагрузить их, если это требуется
        void ReloadResources(float_t dt);

        void PullWatchers();

        void PrintMemoryDump();
        void EnableStackTraceProfiling();

    protected:
        bool IsSingletonCanBeDestroyed() const override { return false; }

    private:
        SR_NODISCARD ResourceType* GetOrCreateResourceType(StringAtom typeName);

        void Remove(const IResource::Ptr& pResource);
        void GC();

    private:
        Vector<IResource::Ptr> m_destroyQueue;
        ResourcesTypes m_resources;

        Map<StringAtom, ResourceLoaderFn> m_resourceLoaders;
        RawPointerHolder<IResourceReloader> m_defaultReloader;

        FileSystemWatcher::Ptr m_fileSystemWatcher;

        std::atomic<bool> m_usePointStackTraceProfiling = false;
        std::atomic<bool> m_isInit = false;
        std::atomic<bool> m_isRun = false;
        std::atomic<bool> m_force = false;
        std::atomic<bool> m_hasDirtyResources = false;
        std::atomic<bool> m_hasRequestedReload = false;

        Optional<Path> m_cacheFolder;

        uint64_t m_lastTime = 0;
        uint64_t m_deltaTime = 0;

        uint64_t m_GCDt = 0;

    };

    template<typename T> SR_HTYPES_NS::Ref<T> ResourceManager::Find(StringAtom id, const IResourceVariant* pVariant) {
        SR_TRACY_ZONE;
        return SR_UTILS_NS::DynamicPointerCast<T>(Find(id, T::GetClassStaticName(), pVariant));
    }

    template<typename T> SR_HTYPES_NS::Ref<T> ResourceManager::Find(const Path& path, const IResourceVariant* pVariant) {
        SR_TRACY_ZONE;
        return SR_UTILS_NS::DynamicPointerCast<T>(Find(SR_UTILS_NS::StringAtom(path.View()), T::GetClassStaticName(), pVariant));
    }
}

struct CoreResLoader {
    template<typename T> SR_NODISCARD static SR_HTYPES_NS::Ref<T> Load(const char* path, const SR_UTILS_NS::IResourceVariant* pVariant = nullptr) {
        return SR_UTILS_NS::DynamicPointerCast<T>(SR_UTILS_NS::ResourceManager::Instance().LoadResource(SR_UTILS_NS::Path(path), T::GetClassStaticName(), pVariant));
    }
    template<typename T> SR_NODISCARD static SR_HTYPES_NS::Ref<T> Load(SR_UTILS_NS::StringView path, const SR_UTILS_NS::IResourceVariant* pVariant = nullptr) {
        return SR_UTILS_NS::DynamicPointerCast<T>(SR_UTILS_NS::ResourceManager::Instance().LoadResource(SR_UTILS_NS::Path(path), T::GetClassStaticName(), pVariant));
    }
    template<typename T> SR_NODISCARD static SR_HTYPES_NS::Ref<T> Load(const SR_UTILS_NS::String& path, const SR_UTILS_NS::IResourceVariant* pVariant = nullptr) {
        return SR_UTILS_NS::DynamicPointerCast<T>(SR_UTILS_NS::ResourceManager::Instance().LoadResource(SR_UTILS_NS::Path(path), T::GetClassStaticName(), pVariant));
    }
    template<typename T> SR_NODISCARD static SR_HTYPES_NS::Ref<T> Load(const SR_UTILS_NS::Path& path, const SR_UTILS_NS::IResourceVariant* pVariant = nullptr) {
        return SR_UTILS_NS::DynamicPointerCast<T>(SR_UTILS_NS::ResourceManager::Instance().LoadResource(path, T::GetClassStaticName(), pVariant));
    }
    template<typename T> SR_NODISCARD static SR_HTYPES_NS::Ref<T> Load(SR_UTILS_NS::StringAtom id, const SR_UTILS_NS::IResourceVariant* pVariant = nullptr) {
        return SR_UTILS_NS::DynamicPointerCast<T>(SR_UTILS_NS::ResourceManager::Instance().LoadResource(id, T::GetClassStaticName(), pVariant));
    }
    SR_NODISCARD static SR_UTILS_NS::Path GetResPath() { return SR_UTILS_NS::ResourceManager::Instance().GetResPath(); }
    SR_NODISCARD static SR_UTILS_NS::Path GetCachePath() { return SR_UTILS_NS::ResourceManager::Instance().GetCachePath(); }
    SR_NODISCARD static const SR_UTILS_NS::Path& GetResPathRef() { return SR_UTILS_NS::ResourceManager::Instance().GetResPathRef(); }
    SR_NODISCARD static const SR_UTILS_NS::Path& GetCachePathRef() { return SR_UTILS_NS::ResourceManager::Instance().GetCachePathRef(); }
};

#endif //SR_ENGINE_COMMON_RESOURCE_MANAGER_H
