//
// Created by Monika on 01.12.2026.
//

#ifndef SR_ENGINE_UTILS_REF_H
#define SR_ENGINE_UTILS_REF_H

#include <Utils/Common/Hashes.h>
#include <Utils/Types/RefObjectBase.h>

namespace SR_HTYPES_NS {
    template<typename T> class WeakRef;

    template<typename T> class Ref {
        template<typename Y> friend class Ref;
        template<typename Y> friend class WeakRef;

        using FreeFunctor = void(*)(T* pObject, RefControlBlock* pControl);

        struct AdoptTag { };

    public:
        using Ptr = Ref<T>;
        using ElementType = T;

        Ref() noexcept = default;
        Ref(std::nullptr_t) noexcept { } /** NOLINT(google-explicit-constructor) */
        Ref(const T* pObject); /** NOLINT(google-explicit-constructor) */
        Ref(const Ref& other) noexcept;
        Ref(Ref&& other) noexcept;
        template<typename Y> requires std::is_convertible_v<Y*, T*> Ref(const Ref<Y>& other) noexcept; /** NOLINT(google-explicit-constructor) */
        template<typename Y> requires std::is_convertible_v<Y*, T*> Ref(Ref<Y>&& other) noexcept; /** NOLINT(google-explicit-constructor) */
        ~Ref();

    public:
        template<typename U = T, typename R = U, typename... Args> SR_NODISCARD static Ref<R> MakeShared(Args&&... args);

        /// shares the block with an existing reference: casts and reflection
        SR_NODISCARD static Ref FromControlBlock(T* pObject, RefControlBlock* pControl) noexcept;

        Ref& operator=(const Ref& other) noexcept;
        Ref& operator=(Ref&& other) noexcept;
        Ref& operator=(T* pObject);

        template<typename Y> SR_NODISCARD Ref<Y> DynamicCast() const;
        template<typename Y> SR_NODISCARD Ref<Y> StaticCast() const;

        SR_NODISCARD SR_FORCE_INLINE operator bool() const noexcept { return m_pControl && m_pControl->IsAlive(); } /** NOLINT(google-explicit-constructor) */
        SR_NODISCARD SR_FORCE_INLINE T& operator*() const noexcept { return *m_pObject; }
        SR_NODISCARD SR_FORCE_INLINE T* operator->() const noexcept { return m_pObject; }
        SR_NODISCARD SR_FORCE_INLINE bool operator==(const Ref& right) const noexcept { return m_pObject == right.m_pObject; }
        SR_NODISCARD SR_FORCE_INLINE bool operator==(const T* pRight) const noexcept { return m_pObject == pRight; }
        SR_NODISCARD SR_FORCE_INLINE bool operator==(std::nullptr_t) const noexcept { return !m_pObject; }

        SR_NODISCARD SR_FORCE_INLINE const T* Get() const noexcept { return m_pObject; }
        SR_NODISCARD SR_FORCE_INLINE T* Get() noexcept { return m_pObject; }
        SR_NODISCARD SR_FORCE_INLINE const T& SR_FASTCALL GetUncheckedRef() const noexcept { return *m_pObject; }
        SR_NODISCARD SR_FORCE_INLINE T& SR_FASTCALL GetUncheckedRef() noexcept { return *m_pObject; }
        SR_NODISCARD SR_FORCE_INLINE const void* GetRawPtr() const noexcept { return static_cast<const void*>(m_pObject); }
        SR_NODISCARD SR_FORCE_INLINE void* GetRawPtr() noexcept { return static_cast<void*>(m_pObject); }
        SR_NODISCARD SR_FORCE_INLINE bool Valid() const noexcept { return m_pControl && m_pControl->IsAlive(); }

        SR_NODISCARD SR_FORCE_INLINE RefControlBlock* GetControlBlock() const noexcept { return m_pControl; }
        SR_NODISCARD SR_FORCE_INLINE uint32_t GetStrongCount() const noexcept { return m_pControl ? m_pControl->GetStrongCount() : 0; }
        SR_NODISCARD SRClass* GetSRClass() const { return m_pControl ? m_pControl->GetSRClass() : nullptr; }

        SR_NODISCARD SR_FORCE_INLINE Ref GetThis() const noexcept { return *this; }
        template<typename Y = T> SR_NODISCARD WeakRef<Y> GetWeakThis() const noexcept;

        /// destroys the object regardless of the ownership and of other references, they become invalid
        bool AutoFree(FreeFunctor freeFunctor);
        bool AutoFree();
        void Reset() noexcept;
        void Swap(Ref& other) noexcept;

    private:
        Ref(T* pObject, RefControlBlock* pControl, AdoptTag) noexcept
            : m_pObject(pObject)
            , m_pControl(pControl)
        { }

    private:
        T* m_pObject = nullptr;
        RefControlBlock* m_pControl = nullptr;

    };

    template<typename T> class WeakRef {
        template<typename Y> friend class WeakRef;
        template<typename Y> friend class Ref;

    public:
        WeakRef() noexcept = default;
        WeakRef(std::nullptr_t) noexcept { } /** NOLINT(google-explicit-constructor) */
        WeakRef(const T* pObject); /** NOLINT(google-explicit-constructor) */
        WeakRef(const Ref<T>& ref) noexcept; /** NOLINT(google-explicit-constructor) */
        WeakRef(const WeakRef& other) noexcept;
        WeakRef(WeakRef&& other) noexcept;
        ~WeakRef();

    public:
        WeakRef& operator=(const WeakRef& other) noexcept;
        WeakRef& operator=(WeakRef&& other) noexcept;
        WeakRef& operator=(const Ref<T>& ref) noexcept;
        WeakRef& operator=(const T* pObject);

        SR_NODISCARD SR_FORCE_INLINE operator bool() const noexcept { return m_pObject && m_pControl && m_pControl->IsAlive(); } /** NOLINT(google-explicit-constructor) */
        SR_NODISCARD SR_FORCE_INLINE bool IsExpired() const noexcept { return !m_pControl || !m_pControl->IsAlive(); }

        SR_NODISCARD Ref<T> Lock() const noexcept;

        SR_NODISCARD SR_FORCE_INLINE RefControlBlock* GetControlBlock() const noexcept { return m_pControl; }
        SR_NODISCARD SR_FORCE_INLINE T* GetUnchecked() const noexcept { return m_pObject; }

        void Reset() noexcept;
        void Swap(WeakRef& other) noexcept;

    private:
        T* m_pObject = nullptr;
        RefControlBlock* m_pControl = nullptr;

    };
}

namespace SR_UTILS_NS {
    template<typename Y, typename T> SR_HTYPES_NS::Ref<Y> SR_FORCE_INLINE DynamicPointerCast(const SR_HTYPES_NS::Ref<T>& pPointer) {
        if constexpr (std::is_same_v<T, void> || std::is_same_v<Y, void>) {
            return SR_HTYPES_NS::Ref<Y>();
        }
        else {
            /// the destination type is always named by the caller, so it is a hard requirement.
            SR_UTILS_NS::RequireCompleteType<Y>();

            if (!pPointer) {
                return SR_HTYPES_NS::Ref<Y>();
            }

            Y* pCasted = nullptr;

            if constexpr (SR_UTILS_NS::IsCompleteTypeV<T>) {
                pCasted = dynamic_cast<Y*>(const_cast<T*>(pPointer.Get()));
            }
            else {
                /// T is only forward declared here, so the cast goes through the type erased SRClass getter
                /// installed where T was complete. for SRClass hierarchies the result is the same as the
                /// direct dynamic_cast above, so it does not matter which branch a translation unit compiled.
                pCasted = dynamic_cast<Y*>(pPointer.GetSRClass());
            }

            return SR_HTYPES_NS::Ref<Y>::FromControlBlock(pCasted, pPointer.GetControlBlock());
        }
    }

    template<typename Y, typename T> SR_HTYPES_NS::Ref<Y> SR_FORCE_INLINE StaticPointerCast(const SR_HTYPES_NS::Ref<T>& pPointer) {
        if constexpr (std::is_same_v<T, void>) {
            return SR_HTYPES_NS::Ref<Y>();
        }
        else {
            if (!pPointer) {
                return SR_HTYPES_NS::Ref<Y>();
            }
            return SR_HTYPES_NS::Ref<Y>::FromControlBlock(static_cast<Y*>(const_cast<T*>(pPointer.Get())), pPointer.GetControlBlock());
        }
    }

    template<typename Y, typename T> SR_HTYPES_NS::Ref<Y> SR_FORCE_INLINE ConstPointerCast(const SR_HTYPES_NS::Ref<T>& pPointer) {
        if constexpr (std::is_same_v<T, void>) {
            return SR_HTYPES_NS::Ref<Y>();
        }
        else {
            if (!pPointer) {
                return SR_HTYPES_NS::Ref<Y>();
            }
            return SR_HTYPES_NS::Ref<Y>::FromControlBlock(const_cast<Y*>(pPointer.Get()), pPointer.GetControlBlock());
        }
    }

    template<typename Y, typename T> SR_HTYPES_NS::Ref<Y> SR_FORCE_INLINE ReinterpretPointerCast(const SR_HTYPES_NS::Ref<T>& pPointer) {
        if constexpr (std::is_same_v<T, void>) {
            return SR_HTYPES_NS::Ref<Y>();
        }
        else {
            if (!pPointer) {
                return SR_HTYPES_NS::Ref<Y>();
            }
            return SR_HTYPES_NS::Ref<Y>::FromControlBlock(reinterpret_cast<Y*>(const_cast<T*>(pPointer.Get())), pPointer.GetControlBlock());
        }
    }

    template<typename Y, typename T> SR_HTYPES_NS::Ref<Y> SR_FORCE_INLINE PolymorphicPointerCast(const SR_HTYPES_NS::Ref<T>& pPointer) {
        if constexpr (std::is_same_v<T, void>) {
            return SR_HTYPES_NS::Ref<Y>();
        }
        else {
        #ifdef SR_DEBUG
            if (pPointer && !DynamicPointerCast<Y, T>(pPointer)) {
                SRHalt("Invalid cast! DynamicPointerCast returned nullptr!");
                return SR_HTYPES_NS::Ref<Y>();
            }
        #endif
            return StaticPointerCast<Y, T>(pPointer);
        }
    }

    namespace RefTraits {
        template<typename T> struct IsRef : std::false_type { };
        template<typename T> struct IsRef<SR_HTYPES_NS::Ref<T>> : std::true_type { };
    }

    template<class T>
    constexpr bool IsRefV = RefTraits::IsRef<RemoveQualifiersT<T>>::value;

    template<class T>
    constexpr bool IsRefObjectV = std::is_base_of_v<SR_HTYPES_NS::RefObjectBase, RemoveQualifiersT<T>>;

    template<typename T> struct InnerType<SR_HTYPES_NS::Ref<T>> {
        using type = typename InnerType<T>::type;
    };
}

namespace SR_HTYPES_NS {
    template<typename T> Ref<T>::Ref(const T* pConstObject) {
        /// this constructor takes ownership of an object without a block, so it needs to know how to delete it
        /// and whether it is an SRClass. T is required to be complete, no silent fallbacks.
        SR_UTILS_NS::RequireCompleteType<T>();

        T* pObject = const_cast<T*>(pConstObject);
        if (!pObject) {
            return;
        }

        m_pObject = pObject;

        if constexpr (std::is_base_of_v<RefObjectBase, T>) {
            m_pControl = pObject->GetRefControlBlock();
        }
        else if constexpr (std::is_polymorphic_v<T>) {
            if (auto&& pBase = dynamic_cast<RefObjectBase*>(pObject)) {
                m_pControl = pBase->GetRefControlBlock();
            }
            else {
                m_pControl = RefControlBlock::Allocate(pObject, &RefHeapOps<T>::Ops, SR_UTILS_NS::RefOwnership::Shared);
            }
        }
        else {
            m_pControl = RefControlBlock::Allocate(pObject, &RefHeapOps<T>::Ops, SR_UTILS_NS::RefOwnership::Shared);
        }

        m_pControl->AcquireStrong();
    }

    template<typename T> Ref<T>::Ref(const Ref& other) noexcept
        : m_pObject(other.m_pObject)
        , m_pControl(other.m_pControl)
    {
        if (m_pControl) {
            m_pControl->AcquireStrong();
        }
    }

    template<typename T> Ref<T>::Ref(Ref&& other) noexcept
        : m_pObject(SR_UTILS_NS::Exchange(other.m_pObject, nullptr))
        , m_pControl(SR_UTILS_NS::Exchange(other.m_pControl, nullptr))
    { }

    template<typename T> template<typename Y> requires std::is_convertible_v<Y*, T*> Ref<T>::Ref(const Ref<Y>& other) noexcept
        : m_pObject(other.m_pObject)
        , m_pControl(other.m_pControl)
    {
        if (m_pControl) {
            m_pControl->AcquireStrong();
        }
    }

    template<typename T> template<typename Y> requires std::is_convertible_v<Y*, T*> Ref<T>::Ref(Ref<Y>&& other) noexcept
        : m_pObject(SR_UTILS_NS::Exchange(other.m_pObject, nullptr))
        , m_pControl(SR_UTILS_NS::Exchange(other.m_pControl, nullptr))
    { }

    template<typename T> Ref<T>::~Ref() {
        Reset();
    }

    template<typename T> template<typename U, typename R, typename... Args> Ref<R> Ref<T>::MakeShared(Args&&... args) {
        U* pRawObject = nullptr;
        if constexpr (SRPooledType<U>) {
            pRawObject = U::GetRefPool().Allocate(std::forward<Args>(args)...);
        }
        else {
            pRawObject = new U(std::forward<Args>(args)...);
        }

        Ref<U> pObject(pRawObject);
        if constexpr (std::is_same_v<R, U>) {
            return pObject;
        }
        else {
            SR_STATIC_ASSERT2((std::is_base_of_v<U, R> || std::is_base_of_v<R, U>), "Invalid type!");
            return SR_UTILS_NS::StaticPointerCast<R, U>(pObject);
        }
    }

    template<typename T> Ref<T> Ref<T>::FromControlBlock(T* pObject, RefControlBlock* pControl) noexcept {
        if (!pObject || !pControl) {
            return Ref();
        }
        pControl->AcquireStrong();
        return Ref(pObject, pControl, AdoptTag());
    }

    template<typename T> Ref<T>& Ref<T>::operator=(const Ref& other) noexcept {
        Ref(other).Swap(*this);
        return *this;
    }

    template<typename T> Ref<T>& Ref<T>::operator=(Ref&& other) noexcept {
        Ref(std::move(other)).Swap(*this);
        return *this;
    }

    template<typename T> Ref<T>& Ref<T>::operator=(T* pObject) {
        if (m_pObject == pObject) {
            return *this;
        }
        Ref(pObject).Swap(*this);
        return *this;
    }

    template<typename T> template<typename Y> Ref<Y> Ref<T>::DynamicCast() const {
        return SR_UTILS_NS::DynamicPointerCast<Y, T>(*this);
    }

    template<typename T> template<typename Y> Ref<Y> Ref<T>::StaticCast() const {
        return SR_UTILS_NS::StaticPointerCast<Y, T>(*this);
    }

    template<typename T> template<typename Y> WeakRef<Y> Ref<T>::GetWeakThis() const noexcept {
        WeakRef<Y> weakRef;
        weakRef.m_pObject = static_cast<Y*>(m_pObject);
        if ((weakRef.m_pControl = m_pControl)) {
            m_pControl->AcquireBlock();
        }
        return weakRef;
    }

    template<typename T> bool Ref<T>::AutoFree(FreeFunctor freeFunctor) {
        if (!Valid()) {
            return false;
        }

        /// the handle is cleared before the object is destroyed, the destructor may read it
        Ref self(std::move(*this));

        if (!self.m_pControl->BeginDestroy()) {
            return false;
        }

        freeFunctor(self.m_pObject, self.m_pControl);
        self.m_pControl->EndDestroy();

        return true;
    }

    template<typename T> bool Ref<T>::AutoFree() {
        if (!Valid()) {
            return false;
        }

        Ref self(std::move(*this));
        return self.m_pControl->DestroyObject();
    }

    template<typename T> void Ref<T>::Reset() noexcept {
        /// cleared before the release: the destructor of the object may reach this handle again
        RefControlBlock* pControl = SR_UTILS_NS::Exchange(m_pControl, nullptr);
        m_pObject = nullptr;

        if (pControl) {
            pControl->ReleaseStrong();
        }
    }

    template<typename T> void Ref<T>::Swap(Ref& other) noexcept {
        T* pObject = other.m_pObject;
        RefControlBlock* pControl = other.m_pControl;
        other.m_pObject = m_pObject;
        other.m_pControl = m_pControl;
        m_pObject = pObject;
        m_pControl = pControl;
    }

    /// ================================================================================================================

    template<typename T> WeakRef<T>::WeakRef(const T* pObject)
        : m_pObject(const_cast<T*>(pObject))
    {
        SR_STATIC_ASSERT2((std::is_base_of_v<RefObjectBase, T>), "WeakRef from a raw pointer requires an object derived from RefObject!");

        if (m_pObject) {
            m_pControl = m_pObject->GetRefControlBlock();
            m_pControl->AcquireBlock();
        }
    }

    template<typename T> WeakRef<T>::WeakRef(const Ref<T>& ref) noexcept
        : m_pObject(ref.m_pObject)
        , m_pControl(ref.m_pControl)
    {
        if (m_pControl) {
            m_pControl->AcquireBlock();
        }
    }

    template<typename T> WeakRef<T>::WeakRef(const WeakRef& other) noexcept
        : m_pObject(other.m_pObject)
        , m_pControl(other.m_pControl)
    {
        if (m_pControl) {
            m_pControl->AcquireBlock();
        }
    }

    template<typename T> WeakRef<T>::WeakRef(WeakRef&& other) noexcept
        : m_pObject(SR_UTILS_NS::Exchange(other.m_pObject, nullptr))
        , m_pControl(SR_UTILS_NS::Exchange(other.m_pControl, nullptr))
    { }

    template<typename T> WeakRef<T>::~WeakRef() {
        Reset();
    }

    template<typename T> WeakRef<T>& WeakRef<T>::operator=(const WeakRef& other) noexcept {
        WeakRef(other).Swap(*this);
        return *this;
    }

    template<typename T> WeakRef<T>& WeakRef<T>::operator=(WeakRef&& other) noexcept {
        WeakRef(std::move(other)).Swap(*this);
        return *this;
    }

    template<typename T> WeakRef<T>& WeakRef<T>::operator=(const Ref<T>& ref) noexcept {
        WeakRef(ref).Swap(*this);
        return *this;
    }

    template<typename T> WeakRef<T>& WeakRef<T>::operator=(const T* pObject) {
        WeakRef(pObject).Swap(*this);
        return *this;
    }

    template<typename T> Ref<T> WeakRef<T>::Lock() const noexcept {
        if (!m_pObject || !m_pControl || !m_pControl->TryAcquireStrong()) {
            return Ref<T>();
        }
        return Ref<T>(m_pObject, m_pControl, typename Ref<T>::AdoptTag());
    }

    template<typename T> void WeakRef<T>::Reset() noexcept {
        RefControlBlock* pControl = SR_UTILS_NS::Exchange(m_pControl, nullptr);
        m_pObject = nullptr;

        if (pControl) {
            pControl->ReleaseBlock();
        }
    }

    template<typename T> void WeakRef<T>::Swap(WeakRef& other) noexcept {
        T* pObject = other.m_pObject;
        RefControlBlock* pControl = other.m_pControl;
        other.m_pObject = m_pObject;
        other.m_pControl = m_pControl;
        m_pObject = pObject;
        m_pControl = pControl;
    }
}

template<typename T> struct SR_UTILS_NS::SRHash<SR_HTYPES_NS::Ref<T>> {
    SR_NODISCARD size_t operator()(SR_HTYPES_NS::Ref<T> const& ptr) const noexcept {
        return CalculateHash<const void*>(ptr.GetRawPtr());
    }
};

namespace std {
    template <typename T> struct less<SR_HTYPES_NS::Ref<T>> {
        bool operator()(const SR_HTYPES_NS::Ref<T>& lhs, const SR_HTYPES_NS::Ref<T>& rhs) const {
            return lhs.GetRawPtr() < rhs.GetRawPtr();
        }
    };
}

#endif //SR_ENGINE_UTILS_REF_H
