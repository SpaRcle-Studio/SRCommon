//
// Created by Monika on 01.12.2026.
//

#ifndef SR_ENGINE_UTILS_REF_ACCESSOR_H
#define SR_ENGINE_UTILS_REF_ACCESSOR_H

#include <Utils/Types/Ref.h>

namespace SR_HTYPES_NS {
    struct RefTypeOps {
        RefControlBlock*(*pGetControlBlock)(const void* pStorage) = nullptr;
        void(*pReset)(void* pStorage) = nullptr;
        bool(*pAssignSRClass)(void* pStorage, SRClass* pObject) = nullptr;
    };

    template<typename T> struct RefTypeOpsFor {
        static RefControlBlock* GetControlBlock(const void* pStorage) {
            return static_cast<const Ref<T>*>(pStorage)->GetControlBlock();
        }

        static void Reset(void* pStorage) {
            static_cast<Ref<T>*>(pStorage)->Reset();
        }

        static bool AssignSRClass(void* pStorage, SRClass* pObject) {
            auto&& ref = *static_cast<Ref<T>*>(pStorage);

            if (!pObject) {
                ref.Reset();
                return true;
            }

            /// sharing is possible only through the block of the object, a new block would mean a second owner
            auto&& pBase = dynamic_cast<RefObjectBase*>(pObject);
            if (!pBase) {
                return false;
            }

            T* pCasted = nullptr;

            if constexpr (SR_UTILS_NS::IsCompleteTypeV<T> && std::is_polymorphic_v<T>) {
                pCasted = dynamic_cast<T*>(pObject);
            }
            else {
                /// T is only forward declared here. The block keeps the pointer of the type it was created for,
                /// for single inheritance it is the same address as the direct cast above.
                pCasted = static_cast<T*>(pBase->GetRefControlBlock()->pObject);
            }

            if (!pCasted) {
                return false;
            }

            ref = Ref<T>::FromControlBlock(pCasted, pBase->GetRefControlBlock());

            return true;
        }

        inline static const RefTypeOps Ops = { &GetControlBlock, &Reset, &AssignSRClass };
    };

    /// Type erased access to a Ref<T> stored in reflected data.
    class SR_COMMON_DLL_API RefAccessor {
    public:
        RefAccessor() = default;
        RefAccessor(void* pStorage, const RefTypeOps* pOps);

    public:
        SR_NODISCARD explicit operator bool() const noexcept { return m_pStorage && m_pOps; }

        SR_NODISCARD bool Valid() const;
        SR_NODISCARD RefControlBlock* GetControlBlock() const;
        SR_NODISCARD SRClass* GetSRClass() const;
        SR_NODISCARD uint32_t GetStrongCount() const;

        void Reset() const;
        bool AssignSRClass(SRClass* pObject) const;

    private:
        void* m_pStorage = nullptr;
        const RefTypeOps* m_pOps = nullptr;

    };
}

#endif //SR_ENGINE_UTILS_REF_ACCESSOR_H
