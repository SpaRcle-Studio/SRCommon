//
// Created by Monika on 01.12.2026.
//

#ifndef SR_ENGINE_UTILS_REF_OBJECT_H
#define SR_ENGINE_UTILS_REF_OBJECT_H

#include <Utils/Types/Ref.h>

namespace SR_HTYPES_NS {
    template<typename T, SR_UTILS_NS::RefOwnership Ownership = SR_UTILS_NS::RefOwnership::Shared> class RefObject : public RefObjectBase {
    public:
        using Ptr = Ref<T>;
        using RefObjectType = T;

        static constexpr SR_UTILS_NS::RefOwnership RefOwnershipPolicy = Ownership;

        SR_NODISCARD Ref<T> GetThis() const {
            return Ref<T>(static_cast<const T*>(this));
        }

        template<typename Y = T> SR_NODISCARD WeakRef<Y> GetWeakThis() const {
            return WeakRef<Y>(static_cast<const Y*>(static_cast<const T*>(this)));
        }

        template<typename U = T, typename R = U, typename... Args> SR_NODISCARD static Ref<R> MakeShared(Args&&... args) {
            return Ref<T>::template MakeShared<U, R>(std::forward<Args>(args)...);
        }

    protected:
        RefObject()
            : RefObjectBase(static_cast<T*>(this), &RefHeapOps<T>::Ops, Ownership)
        { }

        /// a copy is a different object, it never shares the block of the source
        RefObject(const RefObject&)
            : RefObjectBase(static_cast<T*>(this), &RefHeapOps<T>::Ops, Ownership)
        { }

        RefObject& operator=(const RefObject&) noexcept {
            return *this;
        }

        ~RefObject() override = default;

    };
}

#endif //SR_ENGINE_UTILS_REF_OBJECT_H
