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
        {
            CheckDestructor();
        }

        /// a copy is a different object, it never shares the block of the source
        RefObject(const RefObject&)
            : RefObjectBase(static_cast<T*>(this), &RefHeapOps<T>::Ops, Ownership)
        {
            CheckDestructor();
        }

        RefObject& operator=(const RefObject&) noexcept {
            return *this;
        }

        ~RefObject() = default;

    private:
        static constexpr void CheckDestructor() {
            /// the block deletes the object through T, a descendant would lose its destructor
            static_assert(std::has_virtual_destructor_v<T> || std::is_final_v<T>,
                "RefObject<T> requires T to be final or to have a virtual destructor!");
        }

    };
}

#endif //SR_ENGINE_UTILS_REF_OBJECT_H
