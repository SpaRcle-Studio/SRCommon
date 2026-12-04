//
// Created by Codex on 20.11.2026.
//

#ifndef SR_ENGINE_UTILS_REFLECTION_VALUE_POOL_H
#define SR_ENGINE_UTILS_REFLECTION_VALUE_POOL_H

#include <Utils/Reflection/Value.h>

namespace SR_UTILS_NS::Reflection {
    /// Storage for outstanding call results. An acquired Value owns its slot.
    /// The pool survives its caller until all outstanding Values are destroyed.
    /// Acquired Values point into chunks, so the pool grows by new chunks and existing chunks never move.
    class SR_COMMON_DLL_API ValuePool {
    public:
        ValuePool(const TypeInfo* pType, SizeType initialCapacity);
        ValuePool(const ValuePool&) = delete;
        ValuePool& operator=(const ValuePool&) = delete;
        SR_NODISCARD Value Acquire();
        void ReleaseOwner();
        void Release(void* pData);
        SR_NODISCARD SizeType GetCapacity() const noexcept { return m_capacity; }
    private:
        ~ValuePool();
        void AddChunk(SizeType capacity);
        const TypeInfo* m_pType = nullptr;
        /// стек свободных слотов: Acquire и Release за O(1)
        Vector<void*> m_freeSlots;
        Vector<void*> m_chunks;
        Vector<SizeType> m_chunkSizes;
        SizeType m_stride = 0;
        SizeType m_capacity = 0;
        std::atomic<SizeType> m_references = 1;
        std::mutex m_mutex;
    };
}

#endif
