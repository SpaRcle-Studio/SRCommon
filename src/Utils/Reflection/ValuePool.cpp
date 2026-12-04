//
// Created by Codex on 20.11.2026.
//

#include <Utils/Reflection/ValuePool.h>
#include <Utils/Profile/TracyContext.h>

namespace SR_UTILS_NS::Reflection {
    ValuePool::ValuePool(const TypeInfo* pType, const SizeType initialCapacity)
        : m_pType(pType)
    {
        SR_TRACY_ZONE;
        auto&& lifecycle = m_pType->vtable.lifecycle;
        m_stride = ((lifecycle.size + lifecycle.alignment - 1) / lifecycle.alignment) * lifecycle.alignment;
        if (m_stride > 0) {
            AddChunk(SR_MAX(initialCapacity, static_cast<SizeType>(1)));
        }
    }

    ValuePool::~ValuePool() {
        auto&& lifecycle = m_pType->vtable.lifecycle;
        for (SizeType i = 0; i < m_chunks.size(); ++i) {
            IAllocator::GetDefaultAllocator()->Free(m_chunks[i], m_chunkSizes[i], lifecycle.alignment);
        }
    }

    void ValuePool::AddChunk(const SizeType capacity) {
        SR_TRACY_ZONE;
        auto&& lifecycle = m_pType->vtable.lifecycle;
        const SizeType size = m_stride * capacity;
        auto&& pChunk = IAllocator::GetDefaultAllocator()->Allocate(size, lifecycle.alignment);
        m_chunks.emplace_back(pChunk);
        m_chunkSizes.emplace_back(size);
        m_capacity += capacity;
        m_freeSlots.reserve(m_capacity);

        /// первый слот оказывается на вершине стека
        for (SizeType i = capacity; i > 0; --i) {
            m_freeSlots.emplace_back(static_cast<uint8_t*>(pChunk) + (i - 1) * m_stride);
        }
    }

    Value ValuePool::Acquire() {
        void* pData = nullptr;

        {
            std::lock_guard<std::mutex> lock(m_mutex);

            if (m_freeSlots.empty()) {
                if (m_stride == 0) {
                    return {};
                }
                AddChunk(m_capacity);
            }

            pData = m_freeSlots.back();
            m_freeSlots.pop_back();
        }

        m_pType->ConstructAt(pData);
        ++m_references;

        Value result;
        result.m_typeInfo = m_pType;
        result.m_storage = ReflectedValue::MakeFromPointer(pData, ReflectedValueStorageType::Dynamic);
        result.m_pPool = this;
        return result;
    }

    void ValuePool::Release(void* pData) {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_freeSlots.emplace_back(pData);
        }
        ReleaseOwner();
    }

    void ValuePool::ReleaseOwner() {
        if (--m_references == 0) {
            delete this;
        }
    }
}
