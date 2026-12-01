//
// Created by Monika on 01.12.2026.
//

#include <Utils/Types/RefAccessor.h>

namespace SR_HTYPES_NS {
    RefAccessor::RefAccessor(void* pStorage, const RefTypeOps* pOps)
        : m_pStorage(pStorage)
        , m_pOps(pOps)
    { }

    bool RefAccessor::Valid() const {
        auto&& pControl = GetControlBlock();
        return pControl && pControl->IsAlive();
    }

    RefControlBlock* RefAccessor::GetControlBlock() const {
        if (!m_pStorage || !m_pOps) {
            return nullptr;
        }
        return m_pOps->pGetControlBlock(m_pStorage);
    }

    SRClass* RefAccessor::GetSRClass() const {
        auto&& pControl = GetControlBlock();
        return pControl ? pControl->GetSRClass() : nullptr;
    }

    uint32_t RefAccessor::GetStrongCount() const {
        auto&& pControl = GetControlBlock();
        return pControl ? pControl->GetStrongCount() : 0;
    }

    void RefAccessor::Reset() const {
        if (m_pStorage && m_pOps) {
            m_pOps->pReset(m_pStorage);
        }
    }

    bool RefAccessor::AssignSRClass(SRClass* pObject) const {
        if (!m_pStorage || !m_pOps) {
            SRHalt("RefAccessor::AssignSRClass() : accessor is empty!");
            return false;
        }

        if (!m_pOps->pAssignSRClass(m_pStorage, pObject)) {
            SRHalt("RefAccessor::AssignSRClass() : the object can not be shared by this reference!");
            return false;
        }

        return true;
    }
}
