//
// Created by Monika on 01.12.2026.
//

#ifndef SR_ENGINE_UTILS_REF_CONTROL_BLOCK_H
#define SR_ENGINE_UTILS_REF_CONTROL_BLOCK_H

#include <Utils/Common/AssertFwd.h>
#include <Utils/Common/TypeInfo.h>
#include <Utils/TypeTraits/TypeTraits.h>
#include <Utils/Types/FlatHashMap.h>

/// SRClass must be complete here: RefHeapOps<T>::GetSRClass is the single source of truth about the SRClass
/// part of the object at runtime and has to be instantiated the same way in every translation unit.
#include <Utils/TypeTraits/SRClass.h>

/// #define SR_REF_TRACE

namespace SR_UTILS_NS {
    enum class RefOwnership : uint8_t {
        /// the last Ref destroys the object
        Shared,
        /// the owner destroys the object with AutoFree, Ref only observe it
        External
    };
}

namespace SR_HTYPES_NS {
    struct RefControlBlock;

    struct RefOps {
        void(*pDestroyObject)(RefControlBlock& block) = nullptr;
        void(*pReleaseBlock)(RefControlBlock& block) = nullptr;
        SRClass*(*pGetSRClass)(void* pObject) = nullptr;
    };

    enum class RefState : uint8_t {
        Alive,
        /// AutoFree is in progress, references stay valid until the destructor returns
        Destroying,
        Destroyed
    };

    struct SR_COMMON_DLL_API RefControlBlock {
        RefControlBlock() = default;
        RefControlBlock(void* pObject, const RefOps* pOps, SR_UTILS_NS::RefOwnership ownership);

        RefControlBlock(const RefControlBlock&) = delete;
        RefControlBlock& operator=(const RefControlBlock&) = delete;

        SR_NODISCARD static RefControlBlock* Allocate(void* pObject, const RefOps* pOps, SR_UTILS_NS::RefOwnership ownership);
        static void Free(RefControlBlock* pBlock);

        /// A block placed next to the object storage (pools) is taken by RefObjectBase by the address of the object,
        /// so the object constructor does not allocate a separate one.
        static void PushPending(RefControlBlock* pBlock, const void* pStorage, SR_UTILS_NS::SizeType size);
        SR_NODISCARD static bool PopPending(RefControlBlock* pBlock);
        SR_NODISCARD static RefControlBlock* AcquireForObject(const void* pThis, void* pObject, const RefOps* pOps, SR_UTILS_NS::RefOwnership ownership);

        SR_NODISCARD static uint64_t GetAliveCount();
        static bool CheckMemoryLeaks();

        SR_NODISCARD SR_FORCE_INLINE bool IsAlive() const noexcept { return state.load(std::memory_order_acquire) != RefState::Destroyed; }
        SR_NODISCARD SR_FORCE_INLINE uint32_t GetStrongCount() const noexcept { return strongCount.load(std::memory_order_relaxed); }
        SR_NODISCARD SRClass* GetSRClass() const;

        SR_FORCE_INLINE void AcquireStrong() noexcept {
            if (strongCount.fetch_add(1, std::memory_order_relaxed) == 0) {
                AcquireBlock();
            }
        }

        SR_FORCE_INLINE void AcquireBlock() noexcept {
            blockCount.fetch_add(1, std::memory_order_relaxed);
        }

        SR_NODISCARD bool TryAcquireStrong() noexcept;
        void ReleaseStrong();
        void ReleaseBlock();

        SR_NODISCARD bool BeginDestroy() noexcept;
        void EndDestroy();
        bool DestroyObject();
        /// runs the destructor at most once, returns false if the object was already deleted
        bool DeleteObject();

        void OnObjectDestructed();

        void* pObject = nullptr;
        const RefOps* pOps = nullptr;
        std::atomic<uint32_t> strongCount = 0;
        /// WeakRef count + 1 while the object is not destroyed + 1 while strongCount > 0
        std::atomic<uint32_t> blockCount = 1;
        std::atomic<RefState> state = RefState::Alive;
        std::atomic<bool> objectDeleted = false;
        SR_UTILS_NS::RefOwnership ownership = SR_UTILS_NS::RefOwnership::Shared;

    };

    template<typename T> struct RefHeapOps {
        static void DestroyObject(RefControlBlock& block) {
            delete static_cast<T*>(block.pObject);
        }

        static void ReleaseBlock(RefControlBlock& block) {
            RefControlBlock::Free(&block);
        }

        static constexpr auto GetSRClassGetter() {
            if constexpr (std::is_base_of_v<SRClass, T>) {
                return +[](void* pObject) -> SRClass* {
                    return static_cast<SRClass*>(static_cast<T*>(pObject));
                };
            }
            else if constexpr (std::is_polymorphic_v<T>) {
                return +[](void* pObject) -> SRClass* {
                    return dynamic_cast<SRClass*>(static_cast<T*>(pObject));
                };
            }
            else {
                return static_cast<SRClass*(*)(void*)>(nullptr);
            }
        }

        inline static const RefOps Ops = { &DestroyObject, &ReleaseBlock, GetSRClassGetter() };
    };
}

#endif //SR_ENGINE_UTILS_REF_CONTROL_BLOCK_H
