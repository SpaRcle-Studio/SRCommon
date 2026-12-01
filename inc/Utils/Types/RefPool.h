//
// Created by Monika on 01.12.2026.
//

#ifndef SR_ENGINE_UTILS_REF_POOL_H
#define SR_ENGINE_UTILS_REF_POOL_H

#include <Utils/Types/RefObject.h>

namespace SR_HTYPES_NS {
    /// Objects are placed in chunks next to their control blocks. A slot is reused only after the last WeakRef
    /// to it is released, so a stale WeakRef never sees another object in the same memory.
    /// Pooled objects are destroyed only through the block (AutoFree, the last Ref, SRDelete), never by delete.
    template<typename T, SR_UTILS_NS::SizeType ChunkSize = 1024> class RefPool : public SR_UTILS_NS::NonCopyable {
        static_assert(std::is_base_of_v<RefObjectBase, T>, "RefPool requires an object derived from RefObject!");

        struct Slot {
            RefControlBlock block;
            RefPool* pPool = nullptr;
            alignas(T) uint8_t storage[sizeof(T)];
        };

        static_assert(std::is_standard_layout_v<Slot>, "The block must be pointer-interconvertible with the slot!");
        static_assert(alignof(Slot) <= alignof(std::max_align_t), "Chunks are allocated with the default alignment!");

    public:
        using ObjectType = T;

        RefPool() = default;
        ~RefPool() = default;

    public:
        template<typename... Args> SR_NODISCARD T* Allocate(Args&&... args);
        template<typename... Args> SR_NODISCARD Ref<T> Create(Args&&... args);
        void Delete(T* pObject);

        SR_NODISCARD SR_UTILS_NS::SizeType GetAliveCount() const;
        SR_NODISCARD SR_UTILS_NS::SizeType GetCapacity() const;

    private:
        SR_NODISCARD Slot* AcquireSlot();
        void FreeSlot(Slot* pSlot);

        static void DestroyObject(RefControlBlock& block);
        static void ReleaseBlock(RefControlBlock& block);

        inline static const RefOps Ops = { &DestroyObject, &ReleaseBlock, RefHeapOps<T>::GetSRClassGetter() };

    private:
        mutable std::mutex m_mutex;
        Slot* m_pFree = nullptr;
        SR_UTILS_NS::SizeType m_alive = 0;
        SR_UTILS_NS::SizeType m_capacity = 0;

    };

    template<typename T, SR_UTILS_NS::SizeType ChunkSize> template<typename... Args> T* RefPool<T, ChunkSize>::Allocate(Args&&... args) {
        Slot* pSlot = AcquireSlot();
        pSlot->pPool = this;

        auto&& pBlock = new (&pSlot->block) RefControlBlock(static_cast<void*>(pSlot->storage), &Ops, SR_UTILS_NS::RefOwnership::Shared);

        /// the pool lock is not held here: the constructor may create and destroy other pooled objects
        RefControlBlock::PushPending(pBlock, pSlot->storage, sizeof(T));
        T* pObject = new (pSlot->storage) T(std::forward<Args>(args)...);

        if (RefControlBlock::PopPending(pBlock)) {
            SRHalt("RefPool::Allocate() : the object did not take the pooled control block!");
        }

        pBlock->pObject = pObject;

        return pObject;
    }

    template<typename T, SR_UTILS_NS::SizeType ChunkSize> template<typename... Args> Ref<T> RefPool<T, ChunkSize>::Create(Args&&... args) {
        return Ref<T>(Allocate(std::forward<Args>(args)...));
    }

    template<typename T, SR_UTILS_NS::SizeType ChunkSize> void RefPool<T, ChunkSize>::Delete(T* pObject) {
        if (pObject) {
            pObject->GetRefControlBlock()->DestroyObject();
        }
    }

    template<typename T, SR_UTILS_NS::SizeType ChunkSize> SR_UTILS_NS::SizeType RefPool<T, ChunkSize>::GetAliveCount() const {
        std::lock_guard lock(m_mutex);
        return m_alive;
    }

    template<typename T, SR_UTILS_NS::SizeType ChunkSize> SR_UTILS_NS::SizeType RefPool<T, ChunkSize>::GetCapacity() const {
        std::lock_guard lock(m_mutex);
        return m_capacity;
    }

    template<typename T, SR_UTILS_NS::SizeType ChunkSize> typename RefPool<T, ChunkSize>::Slot* RefPool<T, ChunkSize>::AcquireSlot() {
        std::lock_guard lock(m_mutex);

        if (!m_pFree) {
            SR_TRACY_ZONE;

            /// chunks are never returned: references to pooled objects may outlive any owner of the pool
            auto&& pChunk = static_cast<Slot*>(SRMalloc(sizeof(Slot) * ChunkSize));
            for (SR_UTILS_NS::SizeType i = ChunkSize; i > 0; --i) {
                *reinterpret_cast<Slot**>(pChunk[i - 1].storage) = m_pFree;
                m_pFree = &pChunk[i - 1];
            }
            m_capacity += ChunkSize;
        }

        Slot* pSlot = m_pFree;
        m_pFree = *reinterpret_cast<Slot**>(pSlot->storage);
        ++m_alive;

        return pSlot;
    }

    template<typename T, SR_UTILS_NS::SizeType ChunkSize> void RefPool<T, ChunkSize>::FreeSlot(Slot* pSlot) {
        pSlot->block.~RefControlBlock();

        std::lock_guard lock(m_mutex);

        *reinterpret_cast<Slot**>(pSlot->storage) = m_pFree;
        m_pFree = pSlot;
        --m_alive;
    }

    template<typename T, SR_UTILS_NS::SizeType ChunkSize> void RefPool<T, ChunkSize>::DestroyObject(RefControlBlock& block) {
        static_cast<T*>(block.pObject)->~T();
    }

    template<typename T, SR_UTILS_NS::SizeType ChunkSize> void RefPool<T, ChunkSize>::ReleaseBlock(RefControlBlock& block) {
        auto&& pSlot = reinterpret_cast<Slot*>(&block);
        pSlot->pPool->FreeSlot(pSlot);
    }
}

#endif //SR_ENGINE_UTILS_REF_POOL_H
