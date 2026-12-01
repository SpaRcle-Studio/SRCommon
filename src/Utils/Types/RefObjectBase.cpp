//
// Created by Monika on 01.12.2026.
//

#include <Utils/Types/RefObjectBase.h>

namespace SR_HTYPES_NS {
    RefObjectBase::RefObjectBase(void* pObject, const RefOps* pOps, SR_UTILS_NS::RefOwnership ownership)
        : m_pRefControl(RefControlBlock::AcquireForObject(this, pObject, pOps, ownership))
    { }

    RefObjectBase::~RefObjectBase() {
        m_pRefControl->OnObjectDestructed();
    }

    SR_UTILS_NS::RefOwnership RefObjectBase::GetRefOwnership() const noexcept {
        return m_pRefControl->ownership;
    }

    uint32_t RefObjectBase::GetStrongCount() const noexcept {
        return m_pRefControl->GetStrongCount();
    }
}
