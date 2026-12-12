//
// Created by Monika on 28.10.2024.
//

#include <Utils/TypeTraits/Factory.h>
#include <Utils/TypeTraits/SRClassMeta.h>
#include <Utils/Reflection/Value.h>
#include <Utils/Common/Breakpoint.h>
#include <Utils/Platform/Platform.h>
#include <Utils/Debug.h>

namespace SR_UTILS_NS {
    Factory& Factory::Instance() noexcept {
        static std::atomic<Factory*> pInstance = nullptr;
        Factory* pTmp = pInstance.load(std::memory_order_acquire);
        if (pTmp == nullptr) {
            auto&& pNewInstance = new Factory();
            if (!pInstance.compare_exchange_strong(pTmp, pNewInstance, std::memory_order_release, std::memory_order_relaxed)) {
                delete pNewInstance;
            } else {
                pTmp = pNewInstance;
            }
        }
        return *pTmp;
    }

    bool Factory::RegisterImpl(StringAtom moduleName, MetaGetterT metaGetter, AllocatorT allocator, bool isAbstract, const char* typeIdName) {
        auto&& pMeta = metaGetter();
        if (!pMeta) {
            return false;
        }

        auto&& name = pMeta->GetFactoryName();

        if (m_types.count(name) > 0) {
            WriteError("Factory::Register() : type \"{}\" is already registered!"_format(name));
            return false;
        }

        if (m_logRegistration) {
            WriteLog("Factory::Register() : registering type \"{}\""_format(name));
        }

        TypeInfo& info = m_types[name];

        info.allocator = allocator;
        info.isAbstract = isAbstract;
        info.moduleName = moduleName;
        info.metaGetter = metaGetter;
        info.version = pMeta->GetVersion();
        info.isAbstract |= pMeta->IsAbstract();

        m_nameTypeId[StringView(typeIdName)] = name;
        ++m_revision;

        return true;
    }

    bool Factory::UnregisterImpl(const SRClassMeta* pMeta) {
        if (!pMeta) {
            return false;
        }

        auto&& name = pMeta->GetFactoryName();

        auto&& pIt = m_types.find(name);
        if (pIt == m_types.end()) {
            WriteError("Factory::Register() : type \"{}\" is not registered!"_format(name));
            return false;
        }

        if (m_logRegistration) {
            WriteLog("Factory::Unregister() : unregistering type \"{}\""_format(name));
        }

        Reflection::UnregisterObjectTypes(name);

        m_types.erase(pIt);
        ++m_revision;
        return true;
    }

    SR_UTILS_NS::StringAtom Factory::GetName(const SRClassMeta* pMeta, const bool isMustExists) const {
        if (IsRegistered(pMeta)) {
            return pMeta->GetFactoryName(); /// NOLINT
        }

        if (isMustExists) {
            if (!pMeta) {
                SRHalt("Factory::GetName() : meta is nullptr!");
            }
            else {
                SRHalt("Factory::GetName() : meta is not registered!");
            }
        }
        return {};
    }

    Vector<StringAtom> Factory::GetInheritances(StringAtom baseClass) const noexcept {
        Vector<StringAtom> result;
        for (auto&& [name, info] : m_types) {
            if (auto&& pMeta = info.metaGetter()) {
                if (pMeta->IsInherited(baseClass)) {
                    result.push_back(name);
                }
            }
        }
        return result;
    }

    bool Factory::IsAbstract(StringAtom name) const noexcept {
        if (auto&& pIt = m_types.find(name); pIt != m_types.end()) {
            return pIt->second.isAbstract;
        }
        SRHalt("Factory::IsAbstract() : unknown type! Name: {}", name);
        return false;
    }

    SRClass* Factory::CreateBase(StringAtom name) const noexcept {
        SR_TRACY_ZONE;

        auto&& pIt = m_types.find(name);

        if (pIt != m_types.end()) {
            if (pIt->second.isAbstract) {
                SR_ERROR("Factory::CreateBase() : type \"{}\" is abstract!", name);
                return nullptr;
            }

            auto&& pClass = pIt->second.allocator();
            if (pClass) {
                InitNotNulls(pClass);
                return pClass;
            }

            SRHalt("Failed to create object \"{}\"!", name);
            return nullptr;
        }

        SRHalt("Type \"{}\" is not registered!", name);
        return nullptr;
    }

    const SRClassMeta* Factory::GetType(StringAtom name) const noexcept {
        auto&& pIt = m_types.find(name);
        if (pIt != m_types.end()) {
            return pIt->second.metaGetter();
        }
        return nullptr;
    }

    void Factory::ForEachClassInModule(StringAtom moduleName, const SR_HTYPES_NS::Function<void(const SRClassMeta*)>& func) const noexcept {
        for (auto&& [name, info] : m_types) {
            if (info.moduleName == moduleName) {
                if (auto&& pMeta = info.metaGetter()) {
                    func(pMeta);
                }
            }
        }
    }

    void Factory::ForEachClass(const SR_HTYPES_NS::Function<void(const SRClassMeta*)>& func) const noexcept {
        SR_TRACY_ZONE;
        for (auto&& [name, info] : m_types) {
            if (auto&& pMeta = info.metaGetter()) {
                func(pMeta);
            }
        }
    }

    const Factory::TypeInfo* Factory::GetTypeInfo(StringAtom name) const noexcept {
        auto&& pIt = m_types.find(name);
        if (pIt != m_types.end()) {
            return &pIt->second;
        }
        return nullptr;
    }

    void Factory::WriteLog(const String& message) const noexcept {
        if (SR_UTILS_NS::Debug::IsSingletonInitialized()) {
            if (SR_UTILS_NS::Debug::Instance().IsInitialized()) {
                SR_LOG(message);
                return;
            }
        }
        SR_PLATFORM_NS::WriteConsoleLog(String(message).append("\n"));
    }

    void Factory::WriteError(const String& message) const noexcept {
        if (SR_UTILS_NS::Debug::IsSingletonInitialized()) {
            if (SR_UTILS_NS::Debug::Instance().IsInitialized()) {
                SRHalt(message);
                return;
            }
        }
        SR_PLATFORM_NS::WriteConsoleError(String(message).append("\n"));
        SR_MAKE_BREAKPOINT;
    }

    bool Factory::HasBaseClass(StringAtom name, StringAtom baseClass) const noexcept {
        if (auto&& pIt = m_types.find(name); pIt != m_types.end()) {
            if (auto&& pMeta = pIt->second.metaGetter()) {
                return pMeta->IsInherited(baseClass);
            }
        }
        return false;
    }

    void Factory::InitNotNulls(SRClass* pClass) const noexcept {
        pClass->GetMeta()->ForEachProperty([&](const Reflection::Property& property, auto&&) {
            if (property.GetEditorParams().IsNotNull() && !property.GetEditorParams().IsDontInitNull()) {
                auto&& typeInfo = property.GetTypeInfo();
                if (typeInfo.kind != Reflection::TypeKind::SharedPtr) {
                    return;
                }
                auto type = typeInfo.pNext[0]->name;
                if (IsAbstract(type)) {
                    type = GetFirstNonAbstractClass(type);
                }
                if (!type.empty()) {
                    auto&& pNewValue = CreateBase(type);
                    auto&& currentPointer = property.Get(pClass);
                    currentPointer.GetRefAccessor().AssignSRClass(pNewValue);
                }
            }
        });
    }

    StringAtom Factory::GetFirstNonAbstractClass(StringAtom baseClass) const noexcept {
        for (auto&& [name, info] : m_types) {
            if (info.isAbstract) {
                continue;
            }
            if (auto&& pMeta = info.metaGetter()) {
                if (pMeta->IsInherited(baseClass)) {
                    return name;
                }
            }
        }
        return {};
    }

    bool BaseFactory::IsRegistered(const SRClassMeta* pMeta) const {
        return pMeta && GetType(pMeta->GetFactoryName()) == pMeta;
    }
}
