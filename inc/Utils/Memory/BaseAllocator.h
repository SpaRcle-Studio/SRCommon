//
// Created by Monika on 27.04.2025.
//

#ifndef SR_ALLOCATOR_INCLUDE_GUARD
    #error "Do not include Allocator.h directly!"
#endif

SR_COMMON_DLL_API extern bool g_TracyAllocatorInitialized;

namespace SR_UTILS_NS {
    class IAllocator;

    SR_COMMON_DLL_API void SetThreadLocalAllocator(SR_UTILS_NS::IAllocator* pAllocator);
    SR_COMMON_DLL_API SR_UTILS_NS::IAllocator* GetThreadLocalAllocator();

    SR_COMMON_DLL_API extern void OnMemoryAllocated(SR_UTILS_NS::SizeType size);
    SR_COMMON_DLL_API extern void OnMemoryFreed(SR_UTILS_NS::SizeType size);
    SR_COMMON_DLL_API extern SR_UTILS_NS::SizeType GetApplicationHeapSize();

    class SR_COMMON_DLL_API IAllocator {
    public:
        virtual ~IAllocator() = default;

        static IAllocator* GetDefaultAllocator();

        SR_NODISCARD virtual void* Allocate(
            SR_UTILS_NS::SizeType size,
            SR_UTILS_NS::SizeType alignment = alignof(MaxAlignT)
        ) = 0;

        SR_NODISCARD virtual void* ReAllocate(
            void* pMemory,
            SR_UTILS_NS::SizeType size,
            SR_UTILS_NS::SizeType alignment = alignof(MaxAlignT)
        ) = 0;

        virtual void Free(
            void* pMemory,
            SR_UTILS_NS::SizeType size,
            SR_UTILS_NS::SizeType alignment = alignof(MaxAlignT)
        ) = 0;

        virtual void Free(void* pMemory) = 0;
        virtual void ResetMemory() = 0;

        SR_NODISCARD virtual SizeType GetUsedMemory() const { return 0; }

    };
}

SR_COMMON_DLL_API void* SRMalloc(SR_UTILS_NS::SizeType size);
SR_COMMON_DLL_API void* SRReAlloc(void* pMemory, SR_UTILS_NS::SizeType size);
SR_COMMON_DLL_API void SRFree(void* pMemory);

void* SRZLibAlloc(void* opaque, unsigned items, unsigned size);
void SRZLibFree(void* opaque, void* address);

/// std headers are not included yet here
namespace SR_UTILS_NS::AllocatorDetail {
    template<typename T> struct RemoveReference { using Type = T; };
    template<typename T> struct RemoveReference<T&> { using Type = T; };

    template<typename A, typename B> constexpr bool IsSame = false;
    template<typename A> constexpr bool IsSame<A, A> = true;
}

/// The type declares `static RefPool<T>& GetRefPool()`; derived types do not inherit the pool, its slots have the size of T.
template<typename T> concept SRPooledType = requires {
    T::GetRefPool();
    requires SR_UTILS_NS::AllocatorDetail::IsSame<typename SR_UTILS_NS::AllocatorDetail::RemoveReference<decltype(T::GetRefPool())>::Type::ObjectType, T>;
};

template<typename T, typename... Args> T* SRNew(Args&& ...args) {
    T* pObject = nullptr;
    if constexpr (SRPooledType<T>) {
        pObject = T::GetRefPool().Allocate(static_cast<Args&&>(args)...);
    }
    else {
        void* pMemory = SRMalloc(sizeof(T));
        pObject = new(pMemory) T(static_cast<Args&&>(args)...);
    }
    if constexpr (requires(T t) { t.InitializeClass(); }) {
        pObject->InitializeClass();
    }
    return pObject;
}

template<typename T> void SRDelete(T* pObject) {
    if constexpr (requires(T t) { t.DeinitializeClass(); }) {
        pObject->DeinitializeClass();
    }
    if constexpr (SRPooledType<T>) {
        T::GetRefPool().Delete(pObject);
    }
    else {
        pObject->~T();
        SRFree(pObject);
    }
}

void* operator new(SR_UTILS_NS::SizeType size);
void operator delete(void* pMemory) noexcept;
void operator delete(void* pMemory, SR_UTILS_NS::SizeType size) noexcept;
void* operator new[](SR_UTILS_NS::SizeType size);
void operator delete[](void* pMemory) noexcept;
void operator delete[](void* pMemory, SR_UTILS_NS::SizeType size) noexcept;

