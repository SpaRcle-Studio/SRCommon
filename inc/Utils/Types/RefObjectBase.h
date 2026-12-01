//
// Created by Monika on 01.12.2026.
//

#ifndef SR_ENGINE_UTILS_REF_OBJECT_BASE_H
#define SR_ENGINE_UTILS_REF_OBJECT_BASE_H

#include <Utils/Types/RefControlBlock.h>

namespace SR_HTYPES_NS {
    /// The destructor is virtual: many objects are polymorphic only through this base and are deleted
    /// through the type that inherits RefObject, not through the most derived one.
    class SR_COMMON_DLL_API RefObjectBase {
    public:
        SR_NODISCARD SR_FORCE_INLINE RefControlBlock* GetRefControlBlock() const noexcept { return m_pRefControl; }
        SR_NODISCARD SR_UTILS_NS::RefOwnership GetRefOwnership() const noexcept;
        SR_NODISCARD uint32_t GetStrongCount() const noexcept;

    protected:
        RefObjectBase(void* pObject, const RefOps* pOps, SR_UTILS_NS::RefOwnership ownership);
        virtual ~RefObjectBase();

        RefObjectBase(const RefObjectBase&) = delete;
        RefObjectBase& operator=(const RefObjectBase&) noexcept { return *this; }

    private:
        RefControlBlock* m_pRefControl = nullptr;

    };
}

#endif //SR_ENGINE_UTILS_REF_OBJECT_BASE_H
