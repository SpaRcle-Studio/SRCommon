//
// Created by Monika on 01.12.2026.
//

#include <Utils/Types/RefControlBlock.h>
#include <Utils/Types/FlatHashMap.h>
#include <Utils/Platform/Platform.h>

#ifdef SR_REF_TRACE
    #include <Utils/Platform/Stacktrace.h>
#endif

namespace SR_HTYPES_NS::RefControlBlockDetail {
    class BlockAllocator {
        static constexpr SR_UTILS_NS::SizeType ChunkSize = 1024;

        struct alignas(RefControlBlock) Slot {
            uint8_t data[sizeof(RefControlBlock)];
        };

    public:
        void* Allocate() {
            std::lock_guard lock(m_mutex);

            if (!m_pFree) {
                auto&& pChunk = static_cast<Slot*>(SRMalloc(sizeof(Slot) * ChunkSize));
                for (SR_UTILS_NS::SizeType i = 0; i < ChunkSize; ++i) {
                    PushFree(&pChunk[i]);
                }
            }

            Slot* pSlot = m_pFree;
            m_pFree = *reinterpret_cast<Slot**>(pSlot->data);
            m_alive.fetch_add(1, std::memory_order_relaxed);

            return pSlot;
        }

        void Free(RefControlBlock* pBlock) {
            std::lock_guard lock(m_mutex);

        #ifdef SR_REF_TRACE
            m_traces.erase(pBlock);
        #endif

            PushFree(reinterpret_cast<Slot*>(pBlock));

            if (m_alive.fetch_sub(1, std::memory_order_relaxed) == 0) {
                SRHalt("RefControlBlock::Free() : alive count underflow!");
            }
        }

        SR_NODISCARD uint64_t GetAliveCount() const {
            return m_alive.load(std::memory_order_relaxed);
        }

    #ifdef SR_REF_TRACE
        void SetTrace(RefControlBlock* pBlock, SR_UTILS_NS::StringAtom trace) {
            std::lock_guard lock(m_mutex);
            m_traces[pBlock] = trace;
        }

        template<typename Fn> void ForEachTrace(const Fn& fn) {
            std::lock_guard lock(m_mutex);
            for (auto&& [pBlock, trace] : m_traces) {
                fn(pBlock, trace);
            }
        }
    #endif

    private:
        void PushFree(Slot* pSlot) {
            *reinterpret_cast<Slot**>(pSlot->data) = m_pFree;
            m_pFree = pSlot;
        }

    private:
        std::mutex m_mutex;
        Slot* m_pFree = nullptr;
        std::atomic<uint64_t> m_alive = 0;

    #ifdef SR_REF_TRACE
        SR_HTYPES_NS::FlatHashMap<RefControlBlock*, SR_UTILS_NS::StringAtom> m_traces;
    #endif

    };

    struct PendingBlock {
        RefControlBlock* pBlock = nullptr;
        const uint8_t* pBegin = nullptr;
        const uint8_t* pEnd = nullptr;
    };

    struct PendingBlocks {
        static constexpr uint32_t Capacity = 16;
        std::array<PendingBlock, Capacity> blocks;
        uint32_t count = 0;
    };

    /// blocks are freed from any thread and during static destruction, so the allocator is never destroyed
    BlockAllocator& GetAllocator() {
        static BlockAllocator* pAllocator = new BlockAllocator();
        return *pAllocator;
    }

    PendingBlocks& GetPendingBlocks() {
        thread_local PendingBlocks pendingBlocks;
        return pendingBlocks;
    }
}

namespace SR_HTYPES_NS {
    RefControlBlock::RefControlBlock(void* pObject, const RefOps* pOps, SR_UTILS_NS::RefOwnership ownership)
        : pObject(pObject)
        , pOps(pOps)
        , ownership(ownership)
    { }

    RefControlBlock* RefControlBlock::Allocate(void* pObject, const RefOps* pOps, SR_UTILS_NS::RefOwnership ownership) {
        auto&& pBlock = new (RefControlBlockDetail::GetAllocator().Allocate()) RefControlBlock(pObject, pOps, ownership);

    #ifdef SR_REF_TRACE
        RefControlBlockDetail::GetAllocator().SetTrace(pBlock, SR_UTILS_NS::GetStacktrace());
    #endif

        return pBlock;
    }

    void RefControlBlock::Free(RefControlBlock* pBlock) {
        pBlock->~RefControlBlock();
        RefControlBlockDetail::GetAllocator().Free(pBlock);
    }

    void RefControlBlock::PushPending(RefControlBlock* pBlock, const void* pStorage, SR_UTILS_NS::SizeType size) {
        auto&& pending = RefControlBlockDetail::GetPendingBlocks();

        if (pending.count >= RefControlBlockDetail::PendingBlocks::Capacity) {
            SRHalt("RefControlBlock::PushPending() : too deep nested construction of objects with pending blocks!");
            return;
        }

        auto&& pBegin = static_cast<const uint8_t*>(pStorage);
        pending.blocks[pending.count++] = { pBlock, pBegin, pBegin + size };
    }

    bool RefControlBlock::PopPending(RefControlBlock* pBlock) {
        auto&& pending = RefControlBlockDetail::GetPendingBlocks();

        for (uint32_t i = pending.count; i > 0; --i) {
            if (pending.blocks[i - 1].pBlock == pBlock) {
                pending.blocks[i - 1] = pending.blocks[--pending.count];
                return true;
            }
        }

        return false;
    }

    RefControlBlock* RefControlBlock::AcquireForObject(const void* pThis, void* pObject, const RefOps* pOps, SR_UTILS_NS::RefOwnership ownership) {
        auto&& pending = RefControlBlockDetail::GetPendingBlocks();
        auto&& pAddress = static_cast<const uint8_t*>(pThis);

        /// a base subobject is not always at the start of the object, so the whole storage range is checked
        for (uint32_t i = pending.count; i > 0; --i) {
            auto&& entry = pending.blocks[i - 1];
            if (pAddress >= entry.pBegin && pAddress < entry.pEnd) {
                RefControlBlock* pBlock = entry.pBlock;
                pending.blocks[i - 1] = pending.blocks[--pending.count];
                pBlock->ownership = ownership;
                return pBlock;
            }
        }

        return Allocate(pObject, pOps, ownership);
    }

    uint64_t RefControlBlock::GetAliveCount() {
        return RefControlBlockDetail::GetAllocator().GetAliveCount();
    }

    bool RefControlBlock::CheckMemoryLeaks() {
        const uint64_t count = GetAliveCount();
        if (count == 0) {
            return true;
        }

        SR_PLATFORM_NS::WriteConsoleError(SR_FORMAT("Memory leaks detected! Ref control blocks alive: {}\n", count));

    #ifdef SR_REF_TRACE
        RefControlBlockDetail::GetAllocator().ForEachTrace([](RefControlBlock* pBlock, const SR_UTILS_NS::StringAtom& trace) {
            SR_PLATFORM_NS::WriteConsoleError(SR_FORMAT("Block with strong {} trace: {}\n", pBlock->GetStrongCount(), trace.ToCStr()));
        });
    #endif

        return false;
    }

    SRClass* RefControlBlock::GetSRClass() const {
        if (!IsAlive() || !pObject || !pOps->pGetSRClass) {
            return nullptr;
        }
        return pOps->pGetSRClass(pObject);
    }

    bool RefControlBlock::TryAcquireStrong() noexcept {
        uint32_t count = strongCount.load(std::memory_order_relaxed);

        do {
            if (state.load(std::memory_order_acquire) == RefState::Destroyed) {
                return false;
            }

            /// zero strong count of a shared object means it is being destroyed right now
            if (count == 0 && ownership == SR_UTILS_NS::RefOwnership::Shared) {
                return false;
            }
        }
        while (!strongCount.compare_exchange_weak(count, count + 1, std::memory_order_acq_rel, std::memory_order_relaxed));

        if (count == 0) {
            AcquireBlock();
        }

        return true;
    }

    void RefControlBlock::ReleaseStrong() {
        const uint32_t previous = strongCount.fetch_sub(1, std::memory_order_acq_rel);

        if (previous != 1) {
            SRAssert2(previous != 0, "RefControlBlock::ReleaseStrong() : strong count underflow!");
            return;
        }

        if (ownership == SR_UTILS_NS::RefOwnership::Shared) {
            RefState expected = RefState::Alive;
            if (state.compare_exchange_strong(expected, RefState::Destroyed, std::memory_order_acq_rel)) {
                DeleteObject();
                ReleaseBlock();
            }
        }
        else {
            SRAssert2(state.load(std::memory_order_acquire) != RefState::Alive,
                "RefControlBlock::ReleaseStrong() : the last reference to an external object is released, but the object was not freed!");
        }

        ReleaseBlock();
    }

    void RefControlBlock::ReleaseBlock() {
        const uint32_t previous = blockCount.fetch_sub(1, std::memory_order_acq_rel);

        if (previous == 1) {
            pOps->pReleaseBlock(*this);
            return;
        }

        SRAssert2(previous != 0, "RefControlBlock::ReleaseBlock() : block count underflow!");
    }

    bool RefControlBlock::BeginDestroy() noexcept {
        RefState expected = RefState::Alive;
        return state.compare_exchange_strong(expected, RefState::Destroying, std::memory_order_acq_rel);
    }

    void RefControlBlock::EndDestroy() {
        state.store(RefState::Destroyed, std::memory_order_release);
        ReleaseBlock();
    }

    bool RefControlBlock::DestroyObject() {
        if (BeginDestroy()) {
            DeleteObject();
            EndDestroy();
            return true;
        }

        /// called from a free functor of AutoFree that is in progress (the object destroys itself):
        /// the object is deleted here, the outer call finishes the state
        if (state.load(std::memory_order_acquire) == RefState::Destroying) {
            return DeleteObject();
        }

        return false;
    }

    bool RefControlBlock::DeleteObject() {
        if (objectDeleted.exchange(true, std::memory_order_acq_rel)) {
            return false;
        }

        pOps->pDestroyObject(*this);

        return true;
    }

    void RefControlBlock::OnObjectDestructed() {
        objectDeleted.store(true, std::memory_order_release);

        /// the object is deleted directly, not through the block: references must see it as destroyed
        RefState expected = RefState::Alive;
        if (state.compare_exchange_strong(expected, RefState::Destroyed, std::memory_order_acq_rel)) {
            ReleaseBlock();
        }
    }
}
