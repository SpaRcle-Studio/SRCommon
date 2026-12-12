//
// Created by Monika on 17.10.2024.
//

#ifndef SR_COMMON_TYPE_TRAITS_FACTORY_H
#define SR_COMMON_TYPE_TRAITS_FACTORY_H

#include <Utils/Common/StringAtomLiterals.h>
#include <Utils/Types/RefObject.h>
#include <Utils/Types/String.h>
#include <Utils/Profile/TracyContext.h>
#include <Utils/Reflection/ReflectedType.h>

namespace SR_UTILS_NS {
    class SRClassMeta;

    class SR_COMMON_DLL_API BaseFactory {
    public:
        virtual ~BaseFactory() = default;

        SR_NODISCARD virtual const SRClassMeta* GetType(SR_UTILS_NS::StringAtom name) const = 0;
        SR_NODISCARD bool IsRegistered(const SRClassMeta* pMeta) const;
    };

    class SR_COMMON_DLL_API Factory : public BaseFactory {
        using AllocatorT = SRClass* (*)();
        using MetaGetterT = const SRClassMeta*(*)();
    public:
        struct TypeInfo {
            SR_UTILS_NS::StringAtom moduleName;
            AllocatorT allocator;
            MetaGetterT metaGetter = nullptr;
            bool isAbstract = false;
            uint64_t version = 0;
        };
    public:
        SR_NODISCARD static Factory& Instance() noexcept;

        void SetLogRegistration(const bool log) { m_logRegistration = log; }

        SR_NODISCARD SR_UTILS_NS::StringAtom GetName(const SRClassMeta* pMeta, bool isMustExists = true) const;

        template<class T> bool Register(SR_UTILS_NS::StringAtom moduleName);
        template<class T> bool Unregister();

        template<class Y> SR_NODISCARD SR_UTILS_NS::StringAtom GetName(Y* pObject, const bool isMustExists = true) const {
            if (SRVerify(pObject)) {
                return GetName(pObject->GetMeta(), isMustExists);
            }
            return {};
        }

        template<class Y> SR_NODISCARD SR_UTILS_NS::StringAtom GetName() const {
            return GetName(Y::GetMetaStatic(), true);
        }

        template<class Y> SR_NODISCARD SR_UTILS_NS::StringAtom GetNameByTypeId() const {
            std::string_view typeName = typeid(Y*).name();
            if (auto pIt = m_nameTypeId.find(typeName); pIt != m_nameTypeId.end()) {
                return pIt->second;
            }
            SRHalt("Factory::GetNameIncomplete() : type \"{}\" is not registered!"_format(typeName));
            return {};
        }

        template<typename T> SR_NODISCARD SR_HTYPES_NS::Ref<T> Create(SR_UTILS_NS::StringAtom name) const noexcept {
            SR_TRACY_ZONE;

            if constexpr (SR_UTILS_NS::IsRefObjectV<T>) {
                if (auto&& pClass = CreateBase(name)) {
                    if (auto&& pCasted = dynamic_cast<T*>(pClass)) {
                        return SR_HTYPES_NS::Ref<T>(pCasted);
                    }
                    SRHalt("Failed to cast object \"{}\" to type \"{}\"!", name, typeid(T).name());
                    return nullptr;
                }
                return nullptr;
            }
            else {
                static_assert(AlwaysFalseV<T>, "Type must be derived from RefObject! Or your class has private inheritance from RefObject!");
                return nullptr;
            }
        }

        template<typename T> SR_NODISCARD SR_HTYPES_NS::Ref<T> Create() const noexcept {
            return Create<T>(T::GetClassStaticName());
        }

        SR_NODISCARD SRClass* CreateBase(StringAtom name) const noexcept;
        SR_NODISCARD Vector<StringAtom> GetInheritances(SR_UTILS_NS::StringAtom baseClass) const noexcept;
        SR_NODISCARD StringAtom GetFirstNonAbstractClass(StringAtom baseClass) const noexcept;
        SR_NODISCARD bool HasBaseClass(StringAtom name, StringAtom baseClass) const noexcept;
        SR_NODISCARD bool IsAbstract(SR_UTILS_NS::StringAtom name) const noexcept;
        SR_NODISCARD const SRClassMeta* GetType(SR_UTILS_NS::StringAtom name) const noexcept override;
        SR_NODISCARD const TypeInfo* GetTypeInfo(SR_UTILS_NS::StringAtom name) const noexcept;
        void ForEachClassInModule(SR_UTILS_NS::StringAtom moduleName, const SR_HTYPES_NS::Function<void(const SRClassMeta*)>& func) const noexcept;
        void ForEachClass(const SR_HTYPES_NS::Function<void(const SRClassMeta*)>& func) const noexcept;
        /// Меняется при регистрации и снятии типов: мета снятого типа живёт в выгруженном модуле, кеш по ней устарел
        SR_NODISCARD uint64_t GetRevision() const noexcept { return m_revision; }

    private:
        bool RegisterImpl(SR_UTILS_NS::StringAtom moduleName, MetaGetterT metaGetter, AllocatorT allocator, bool isAbstract, const char* typeIdName);
        bool UnregisterImpl(const SRClassMeta* pMeta);

        void InitNotNulls(SRClass* pClass) const noexcept;
        void WriteLog(const String& message) const noexcept;
        void WriteError(const String& message) const noexcept;

    private:
        SR_HTYPES_NS::FlatHashMap<StringView, StringAtom> m_nameTypeId;
        SR_HTYPES_NS::FlatHashMap<SR_UTILS_NS::StringAtom, TypeInfo> m_types;
        uint64_t m_revision = 0;
        bool m_logRegistration = false;

    };

    template<class T> bool Factory::Register(SR_UTILS_NS::StringAtom moduleName) {
        if constexpr (std::is_same_v<T, void>) {
            static_assert(AlwaysFalseV<T>, "Type must be specified!");
        }
        else if constexpr (!std::is_default_constructible_v<T> && !std::is_abstract_v<T>) {
            static_assert(AlwaysFalseV<T>, "Non abstract type must be default constructible!");
        }
        else {
            AllocatorT allocator = nullptr;
            if constexpr (!std::is_abstract_v<T>) {
                allocator = []() -> SRClass * {
                    return static_cast<SRClass *>(SRNew<T>());
                };
            }

            if (!RegisterImpl(moduleName, T::GetMetaStatic, allocator, std::is_abstract_v<T>, typeid(T*).name())) {
                return false;
            }

            /// Ref<T> может прийти из сериализованных данных раньше, чем C++ код запросит его тип
            if constexpr (std::is_base_of_v<SR_HTYPES_NS::RefObjectBase, T>) {
                Reflection::TypeOf<SR_HTYPES_NS::Ref<T>>();
            }

            return true;
        }

        return false;
    }

    template<class T> bool Factory::Unregister() {
        return UnregisterImpl(T::GetMetaStatic());
    }
}

#endif //SR_COMMON_TYPE_TRAITS_FACTORY_H
