//
// Created by Monika on 01.12.2026.
//

#ifndef SR_ENGINE_UTILS_REF_OBJECT_BASE_H
#define SR_ENGINE_UTILS_REF_OBJECT_BASE_H

#include <Utils/Types/RefControlBlock.h>

namespace SR_HTYPES_NS {
    /// Non-virtual on purpose: an object that can be referenced by Ref pays only for the block pointer.
    /// RefObject<T> requires T to be final or to have a virtual destructor, because the block deletes through T.
    class SR_COMMON_DLL_API RefObjectBase {
    public:
        SR_NODISCARD SR_FORCE_INLINE RefControlBlock* GetRefControlBlock() const noexcept { return m_pRefControl; }
        SR_NODISCARD SR_UTILS_NS::RefOwnership GetRefOwnership() const noexcept;
        SR_NODISCARD uint32_t GetStrongCount() const noexcept;

    protected:
        RefObjectBase(void* pObject, const RefOps* pOps, SR_UTILS_NS::RefOwnership ownership);
        ~RefObjectBase();

        RefObjectBase(const RefObjectBase&) = delete;
        RefObjectBase& operator=(const RefObjectBase&) noexcept { return *this; }

    private:
        RefControlBlock* m_pRefControl = nullptr;

    };
}

#endif //SR_ENGINE_UTILS_REF_OBJECT_BASE_H
