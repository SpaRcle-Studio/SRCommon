//
// Created by Monika on 04.10.2024.
//

#include <Utils/ECS/Component.h>
#include <Utils/ECS/LayerManager.h>
#include <Utils/ECS/TagManager.h>
#include <Utils/ECS/Prefab.h>
#include <Utils/ECS/SceneObject.h>
#include <Utils/UI/LayoutRebuilder.h>
#include <Utils/ECS/GameObject.h>
#include <Utils/ECS/EntityRef.h>
#include <Utils/Reflection/SRClassUtils.h>
#include <Utils/World/SceneUpdater.h>
#include <Utils/World/Scene.h>
#include <Utils/FileSystem/PathDataAccessor.h>
#include <Utils/Serialization/SRASerialization.h>
#include <Utils/Profile/TracyContext.h>
#include <Utils/Common/HashManager.h>

#include <Codegen/SceneObject.generated.hpp>

namespace SR_UTILS_NS {
    namespace {
        static constexpr SerializationId prefabOverrideObjectId = SerializationId::Create("prefabOverrideObject");
        static constexpr SerializationId overridesId = SerializationId::Create("prefabOverrides");
        static constexpr SerializationId itemId = SerializationId::Create("override");
        static constexpr SerializationId targetId = SerializationId::Create("targetId");
        static constexpr SerializationId propertyId = SerializationId::Create("property");
        static constexpr SerializationId propertyPathId = SerializationId::Create("propertyPath");
        static constexpr SerializationId pathItemId = SerializationId::Create("property");
        static constexpr SerializationId valueId = SerializationId::Create("value");
        static constexpr SerializationId objectDataId = SerializationId::Create("objectData");
    }

    uint32_t SceneObject::GetHierarchyObjectCount() const {
        uint32_t count = 1;
        for (auto&& pChild : m_children) {
            count += pChild->GetHierarchyObjectCount();
        }
        return count;
    }

    SceneObject::SceneObject()
        : Super()
    {
        SetLayer(SR_UTILS_NS::LayerManager::GetDefaultLayer());
        SetTag(SR_UTILS_NS::TagManager::GetDefaultTag());
    }

    SceneObject::SceneObject(StringAtom name)
        : Super()
        , m_name(name)
    {
        SetLayer(SR_UTILS_NS::LayerManager::GetDefaultLayer());
        SetTag(SR_UTILS_NS::TagManager::GetDefaultTag());
    }

    SceneObject::~SceneObject() {
        SRAssert2(m_children.empty(), "SceneObject has children!");
        if (GetPrefab()) {
            UnlinkPrefab();
        }
        SRAssert(!GetPrefab());
    }

    SceneObject::Ptr SceneObject::Find(const std::string_view& name) const noexcept {
        return Find(SR_HASH_STR_REGISTER(name));
    }

    SceneObject::Ptr SceneObject::CloneSceneObject() const {
        SR_TRACY_ZONE;

        SR_UTILS_NS::SceneObject::Ptr pClone = SR_UTILS_NS::Factory::Instance().Create<SceneObject>(GetMeta()->GetFactoryName());
        if (!pClone) {
            SRHalt("Failed to clone scene object! Factory returned nullptr!");
            return nullptr;
        }

        CloneTo(*pClone);

        return pClone;
    }

    bool SceneObject::Load(IDeserializer& deserializer) {
        SR_TRACY_ZONE;

        if (!Super::Load(deserializer)) {
            return false;
        }

        static constexpr SR_UTILS_NS::SerializationId prefabId = SR_UTILS_NS::SerializationId::Create("prefab");
        String prefabPath;
        deserializer.ReadString(prefabPath, prefabId);

        if (!prefabPath.empty()) {
            if (auto&& pPrefab = CoreResLoader::Load<Prefab>(SR_UTILS_NS::Path(prefabPath))) {
                if (GetComponentsCount() > 0) {
                    SR_ERROR("SceneObject::Load() : prefab not loaded, but components are present! Path: {}", prefabPath);
                    RemoveComponents();
                }

                if (!GetChildrenRef().empty()) {
                    SR_ERROR("SceneObject::Load() : prefab not loaded, but children are present! Path: {}", prefabPath);
                    DestroyChildren();
                }

                m_isPrefabLoadingState = true;

                if (!pPrefab->LoadToSO(this)) {
                    SR_ERROR("SceneObject::Load() : failed to apply prefab! Path: {}", prefabPath);
                }
                else {
                    SetPrefab(pPrefab, true);
                }

                m_isPrefabLoadingState = false;
            }
            else {
                SR_ERROR("SceneObject::Load() : failed to load prefab! Path: {}", prefabPath);
            }
        }

        if (IsPrefabOwner()) {
            m_prefabPropertyOverrides.clear();
        }
        const uint64_t count = deserializer.BeginArray(overridesId);
        for (uint32_t i = 0; i < count; ++i) {
            if (!deserializer.BeginItem(itemId, i)) {
                continue;
            }
            PrefabPropertyOverride prefabOverride;
            deserializer.ReadUInt(prefabOverride.targetId, targetId);
            const uint64_t pathSize = deserializer.BeginArray(propertyPathId);
            for (uint32_t pathIndex = 0; pathIndex < pathSize; ++pathIndex) {
                if (deserializer.BeginItem(pathItemId, pathIndex)) {
                    StringAtom pathPart;
                    deserializer.ReadString(pathPart, propertyId);
                    prefabOverride.propertyPath.emplace_back(pathPart);
                    deserializer.EndItem();
                }
            }
            if (pathSize > 0) {
                deserializer.EndArray();
            }
            Serialization::Load(deserializer, prefabOverride.value, valueId);
            deserializer.ReadString(prefabOverride.objectData, objectDataId);
            m_prefabPropertyOverrides.emplace_back(std::move(prefabOverride));
            deserializer.EndItem();
        }
        if (count > 0) {
            deserializer.EndArray();
        }

        ApplyPrefabPropertyOverrides();

        return true;
    }

    void SceneObject::Save(ISerializer& serializer) const {
        Super::Save(serializer);

        if (!IsPrefabOwner() || m_prefabPropertyOverrides.empty()) {
            return;
        }

        serializer.BeginArray(m_prefabPropertyOverrides.size(), overridesId);
        for (const PrefabPropertyOverride& prefabOverride : m_prefabPropertyOverrides) {
            serializer.BeginItem(itemId);
            serializer.WriteUInt(prefabOverride.targetId, targetId);
            serializer.BeginArray(prefabOverride.propertyPath.size(), propertyPathId);
            for (StringAtom pathPart : prefabOverride.propertyPath) {
                serializer.BeginItem(pathItemId);
                serializer.WriteString(pathPart.ToStringView(), propertyId);
                serializer.EndItem();
            }
            serializer.EndArray();
            if (prefabOverride.value) {
                Serialization::Save(serializer, prefabOverride.value, valueId);
            }
            if (!prefabOverride.objectData.empty()) {
                serializer.WriteString(prefabOverride.objectData, objectDataId);
            }
            serializer.EndItem();
        }
        serializer.EndArray();
    }

    SceneObject* SceneObject::GetPrefabOwner() noexcept {
        SceneObject* pCurrent = this;
        while (pCurrent && !pCurrent->IsPrefabOwner()) {
            pCurrent = const_cast<SceneObject*>(pCurrent->GetParent().Get());
        }
        return pCurrent;
    }

    const SceneObject* SceneObject::GetPrefabOwner() const noexcept {
        return const_cast<SceneObject*>(this)->GetPrefabOwner();
    }

    Entity* SceneObject::FindPrefabEntity(EntityId sourceId) noexcept {
        if (GetPrefabSourceId() == sourceId) {
            return this;
        }
        for (auto&& pComponent : GetComponents()) {
            if (pComponent->GetPrefabSourceId() == sourceId) {
                return const_cast<Component*>(pComponent.Get());
            }
        }
        for (auto&& pChild : GetChildrenRef()) {
            if (pChild->IsPrefabOwner()) {
                continue;
            }
            if (Entity* pEntity = pChild->FindPrefabEntity(sourceId)) {
                return pEntity;
            }
        }
        return nullptr;
    }

    static const Reflection::Property* FindPropertyBySerializeName(SRClass*& pOwner, StringAtom serializeName) {
        const Reflection::Property* pResult = nullptr;
        pOwner->GetMeta()->ForEachProperty([&](const Reflection::Property& property, uint64_t) {
            if (!pResult && property.GetSerializeName() == serializeName) {
                pResult = &property;
            }
        });
        if (!pResult) {
            auto&& pPropertiesObject = pOwner->GetPropertiesObject();
            if (pPropertiesObject && pPropertiesObject != pOwner) {
                pPropertiesObject->GetMeta()->ForEachProperty([&](const Reflection::Property& property, uint64_t) {
                    if (!pResult && property.GetSerializeName() == serializeName) {
                        pResult = &property;
                    }
                });
                if (pResult) {
                    pOwner = pPropertiesObject;
                }
            }
        }
        return pResult;
    }

    static const Reflection::Property* ResolvePrefabProperty(Entity* pTarget, const Vector<StringAtom>& propertyPath, SRClass*& pOwner) {
        pOwner = pTarget;
        if (!pOwner || propertyPath.empty()) {
            return nullptr;
        }
        for (uint32_t i = 0; i + 1 < propertyPath.size(); ++i) {
            const Reflection::Property* pProperty = FindPropertyBySerializeName(pOwner, propertyPath[i]);
            if (!pProperty) {
                return nullptr;
            }
            pOwner = pProperty->Get(pOwner).GetSRClass();
            if (!pOwner) {
                return nullptr;
            }
        }
        return FindPropertyBySerializeName(pOwner, propertyPath.back());
    }

    void SceneObject::OnEntityIdReplaced(const EntityReplaceMap& replaceMap) {
        Super::OnEntityIdReplaced(replaceMap);
        for (auto&& prefabOverride : m_prefabPropertyOverrides) {
            ReplaceEntityReferences(prefabOverride.value.AsRef(), replaceMap);
        }
    }

    void SceneObject::ApplyPrefabPropertyOverrides(const bool pendingOnly) {
        if (!IsPrefabOwner()) {
            return;
        }
        for (PrefabPropertyOverride& prefabOverride : m_prefabPropertyOverrides) {
            if (pendingOnly && !prefabOverride.isPending) {
                continue;
            }
            prefabOverride.isPending = true;
            Entity* pTarget = FindPrefabEntity(prefabOverride.targetId);
            SRClass* pPropertyOwner = nullptr;
            const Reflection::Property* pProperty = ResolvePrefabProperty(pTarget, prefabOverride.propertyPath, pPropertyOwner);
            if (!pProperty) {
                SR_WARN("SceneObject::ApplyPrefabPropertyOverrides() : unresolved override target {}! Path: {}", prefabOverride.targetId, prefabOverride.propertyPath);
                continue;
            }
            if (!prefabOverride.objectData.empty()) {
                if (auto&& pObject = pProperty->Get(pPropertyOwner).GetSRClass()) {
                    SRADeserializer objectDeserializer;
                    if (objectDeserializer.LoadFromString(prefabOverride.objectData)) {
                        if (auto&& pSerializable = dynamic_cast<Serializable*>(pObject)) {
                            prefabOverride.isPending = false;
                            Serialization::Load(objectDeserializer, *pSerializable, prefabOverrideObjectId);
                        }
                    }
                }
                continue;
            }
            if (!prefabOverride.value || (prefabOverride.value.IsSharedPtr() && !prefabOverride.value.GetSRClass())) {
                SR_WARN("SceneObject::ApplyPrefabPropertyOverrides() : empty pointer value for target {}!", prefabOverride.targetId);
                continue;
            }
            if (pProperty->GetTypeInfo() != prefabOverride.value.GetTypeInfo()) {
                SR_WARN("SceneObject::ApplyPrefabPropertyOverrides() : type mismatch for target {}!", prefabOverride.targetId);
                continue;
            }
            prefabOverride.isPending = false;
            pProperty->Set(pPropertyOwner, prefabOverride.value);
            pProperty->OnChanged(pPropertyOwner);
        }
    }

    void SceneObject::SetPrefabPropertyOverride(Entity* pTarget, SRClass* pPropertyOwner, const Reflection::Property& property, const Vector<StringAtom>& propertyPath) {
        SceneObject* pOwner = GetPrefabOwner();
        if (!pOwner || !pTarget || !pPropertyOwner || propertyPath.empty() || pTarget->GetPrefabSourceId() == SR_INVALID_ENTITY_ID) {
            return;
        }
        for (auto pIt = pOwner->m_prefabPropertyOverrides.begin(); pIt != pOwner->m_prefabPropertyOverrides.end(); ) {
            if (pIt->targetId == pTarget->GetPrefabSourceId() && pIt->propertyPath.size() == 1 && propertyPath.size() > 1 &&
                pIt->propertyPath.front() == propertyPath.front() && pIt->value && pIt->value.IsSharedPtr() && !pIt->value.GetSRClass())
            {
                pIt = pOwner->m_prefabPropertyOverrides.erase(pIt);
            }
            else {
                ++pIt;
            }
        }
        for (PrefabPropertyOverride& prefabOverride : pOwner->m_prefabPropertyOverrides) {
            if (prefabOverride.targetId == pTarget->GetPrefabSourceId() && prefabOverride.propertyPath == propertyPath) {
                prefabOverride.value = property.Get(pPropertyOwner).Copy();
                prefabOverride.isPending = false;
                return;
            }
        }
        pOwner->m_prefabPropertyOverrides.emplace_back(PrefabPropertyOverride {
            pTarget->GetPrefabSourceId(), propertyPath, property.Get(pPropertyOwner).Copy(), String()
        });
    }

    void SceneObject::SetPrefabObjectOverride(Entity* pTarget, SRClass* pObject, const Vector<StringAtom>& propertyPath) {
        SceneObject* pOwner = GetPrefabOwner();
        auto&& pSerializable = dynamic_cast<Serializable*>(pObject);
        if (!pOwner || !pTarget || !pSerializable || propertyPath.empty() || pTarget->GetPrefabSourceId() == SR_INVALID_ENTITY_ID) {
            return;
        }
        SRASerializer objectSerializer;
        objectSerializer.SetWriteDefaults(true);
        Serialization::Save(objectSerializer, *pSerializable, prefabOverrideObjectId);
        for (PrefabPropertyOverride& prefabOverride : pOwner->m_prefabPropertyOverrides) {
            if (prefabOverride.targetId == pTarget->GetPrefabSourceId() && prefabOverride.propertyPath == propertyPath) {
                prefabOverride.value = Reflection::Value();
                prefabOverride.objectData = objectSerializer.ToString();
                prefabOverride.isPending = false;
                return;
            }
        }
        pOwner->m_prefabPropertyOverrides.emplace_back(PrefabPropertyOverride {
            pTarget->GetPrefabSourceId(), propertyPath, Reflection::Value(), objectSerializer.ToString()
        });
    }

    bool SceneObject::HasPrefabPropertyOverride(const Entity* pTarget, const Vector<StringAtom>& propertyPath) const {
        const SceneObject* pOwner = GetPrefabOwner();
        if (!pOwner || !pTarget) {
            return false;
        }
        for (const PrefabPropertyOverride& prefabOverride : pOwner->m_prefabPropertyOverrides) {
            if (prefabOverride.targetId == pTarget->GetPrefabSourceId() && prefabOverride.propertyPath == propertyPath) {
                return true;
            }
        }
        return false;
    }

    bool SceneObject::RevertPrefabPropertyOverride(Entity* pTarget, const Vector<StringAtom>& propertyPath) {
        SceneObject* pOwner = GetPrefabOwner();
        if (!pOwner || !pOwner->GetPrefab() || !pTarget || propertyPath.empty()) {
            return false;
        }
        Entity* pSource = pOwner->GetPrefab()->GetData()->FindPrefabEntity(pTarget->GetPrefabSourceId());
        SRClass* pSourcePropertyOwner = nullptr;
        const Reflection::Property* pSourceProperty = ResolvePrefabProperty(pSource, propertyPath, pSourcePropertyOwner);
        SRClass* pTargetPropertyOwner = nullptr;
        const Reflection::Property* pTargetProperty = ResolvePrefabProperty(pTarget, propertyPath, pTargetPropertyOwner);
        if (!pSourceProperty || !pTargetProperty) {
            return false;
        }
        for (auto pIt = pOwner->m_prefabPropertyOverrides.begin(); pIt != pOwner->m_prefabPropertyOverrides.end(); ++pIt) {
            if (pIt->targetId == pTarget->GetPrefabSourceId() && pIt->propertyPath == propertyPath) {
                if (!pIt->objectData.empty()) {
                    auto&& pSourceObject = pSourceProperty->Get(pSourcePropertyOwner).GetSRClass();
                    auto&& pTargetObject = pTargetProperty->Get(pTargetPropertyOwner).GetSRClass();
                    auto&& pSourceSerializable = dynamic_cast<Serializable*>(pSourceObject);
                    auto&& pTargetSerializable = dynamic_cast<Serializable*>(pTargetObject);
                    if (!pSourceSerializable || !pTargetSerializable) {
                        return false;
                    }
                    SRASerializer objectSerializer;
                    objectSerializer.SetWriteDefaults(true);
                    Serialization::Save(objectSerializer, *pSourceSerializable, prefabOverrideObjectId);
                    auto&& pDeserializer = objectSerializer.CreateDeserializer();
                    Serialization::Load(*pDeserializer, *pTargetSerializable, prefabOverrideObjectId);
                }
                else {
                    pTargetProperty->Set(pTargetPropertyOwner, pSourceProperty->Get(pSourcePropertyOwner));
                    pTargetProperty->OnChanged(pTargetPropertyOwner);
                }
                pOwner->m_prefabPropertyOverrides.erase(pIt);
                return true;
            }
        }
        return false;
    }

    bool SceneObject::MoveToTree(const SceneObject::Ptr& pDestination) {
        if (m_parent) {
            if (const SceneObject::Ptr pCopy = m_parent) {
                pCopy->RemoveChild(this);
            }
        }

        if (pDestination) {
            return pDestination->AddChild(this);
        }
        else {
            /// Если объект был выключен, нужно просигналить сцене чтобы она его включила.
            SetDirty(true);
        }

        if (GetParent()) {
            SRHalt("SceneObject::MoveToTree() : SO has parent!");
            return false;
        }

        return true;
    }

    bool SceneObject::SetDirty(bool dirty) {
        return SetDirtyImpl(dirty, true);
    }

    bool SceneObject::SetDirtyImpl(bool dirty, bool targetsDirty) {
        if (dirty) {
            LayoutRebuilder::MarkDirty(*this, false, targetsDirty);
        }

        /// Чистый объект с грязными потомками - очистку нужно спустить к ним
        if (IsDirty() == dirty && (dirty || !m_hasDirtyChildren)) {
            return dirty;
        }

        if (IComponentable::SetDirty(dirty) && !dirty) {
            return true; /// несмогли очистить флаг, объект еще грязный
        }

        /// Грязный флаг передаем вверх (предкам - как m_hasDirtyChildren), а чистый вниз
        if (dirty) {
            if (m_parent) {
                m_parent->MarkChildrenDirty(targetsDirty);
            }
            else if (m_scene) {
                /// дошли до верха иерархии, сообщаем о необходимости обновления дерева сцены
                m_scene->GetSceneUpdater()->SetDirty();
            }

            return true;
        }

        for (auto&& children : m_children) {
            if (children->SetDirty(dirty)) {
                IComponentable::SetDirty(true);
                m_hasDirtyChildren = true;
                return true; /// несмогли очистить флаг, объект еще грязный
            }
        }

        m_hasDirtyChildren = false;

        return false;
    }

    void SceneObject::MarkChildrenDirty(bool targetsDirty) {
        /// Без остановки на уже помеченном предке: во время Build флаг предка ещё не пересчитан (UpdateHasDirtyChildren),
        /// и без SetDirty сцены новый грязный объект ждал бы следующего изменения
        /// UI-ввод уведомляет сам изменённый объект, а не его предки
        LayoutRebuilder::MarkDirty(*this, false, targetsDirty, false);

        m_hasDirtyChildren = true;

        if (m_parent) {
            m_parent->MarkChildrenDirty(targetsDirty);
        }
        else if (m_scene) {
            m_scene->GetSceneUpdater()->SetDirty();
        }
    }

    void SceneObject::UpdateHasDirtyChildren() {
        m_hasDirtyChildren = false;

        for (auto&& pChild : m_children) {
            if (pChild->IsDirty() || pChild->m_hasDirtyChildren) {
                m_hasDirtyChildren = true;
                return;
            }
        }
    }

    void SceneObject::SetPrefab(const Prefab::Ptr& pPrefab, bool isOwner) { /// NOLINT (recursion)
        SRAssert2(pPrefab, "Invalid prefab!");
        SRAssert2(!GetPrefab() && !IsPrefabOwner(), "Prefab is already set!");

        if (pPrefab && !GetPrefab()) {
            m_prefabInfo.pPrefab = pPrefab;
            m_prefabInfo.pPrefab->AddUsePoint();
        }
        else {
            return;
        }

        m_prefabInfo.isOwner = isOwner;

        for (auto&& child : m_children) {
            /// наткнулись на другой префаб
            if (child->IsPrefabOwner()) {
                continue;
            }
            child->SetPrefab(pPrefab, false);
        }
    }

    void SceneObject::UnlinkPrefab() { /// NOLINT (recursion)
        SRAssert2(GetPrefab(), "Is not a prefab!");

        m_prefabInfo.isOwner = false;

        if (m_prefabInfo.pPrefab) {
            m_prefabInfo.pPrefab->RemoveUsePoint();
            m_prefabInfo.pPrefab = nullptr;
        }

        for (auto&& pChild : m_children) {
            /// наткнулись на другой префаб или он не задан
            if (pChild->IsPrefabOwner() || !pChild->GetPrefab()) {
                continue;
            }
            pChild->UnlinkPrefab();
        }
    }

    void SceneObject::SetLayer(StringAtom layer) {
        SRAssert(!layer.Empty());

        if (LayerManager::GetDefaultLayer() == layer && m_parent) {
            layer = m_parent->GetLayer();
        }

        if (layer == m_layer && m_cachedLayer == m_layer) {
            return;
        }

        ForEachComponent([](auto&& component) -> bool {
            component.OnBeforeLayerChanged();
            return true;
        });

        m_cachedLayer = m_layer = layer;

        ForEachComponent([](auto&& component) -> bool {
            component.OnLayerChanged();
            return true;
        });

        for (auto&& pChild : m_children) {
            pChild->OnParentLayerChanged();
        }
    }

    SceneObject::Ptr SceneObject::Find(StringAtom name) const noexcept {
        for (auto&& pChild : m_children) {
            if (pChild->GetName() == name) {
                return pChild;
            }
        }

        return SceneObject::Ptr();
    }

    Path SceneObject::GetPrefabPath() const {
        return m_prefabInfo.pPrefab ? m_prefabInfo.pPrefab->GetResourcePath() : Path();
    }

    bool SceneObject::PostLoad(bool force) {
        /// Во всех фазах: объект только с грязными потомками сам не обрабатывается, к потомкам идём без force
        if (!force && !IsDirty()) {
            if (m_hasDirtyChildren) {
                for (auto&& pChild : m_children) {
                    pChild->PostLoad(false);
                }
            }
            return false;
        }

        SR_TRACY_ZONE;

        if (!IComponentable::PostLoad(force)) {
            return false;
        }

        for (auto&& pChild : m_children) {
            pChild->PostLoad(true);
        }

        return true;
    }

    void SceneObject::SetEnabled(bool value) {
        if (m_isEnabled == value) {
            return;
        }

        m_isEnabled = value;

        /// UIInputRouter собирает цели без учёта активности, а (раз)регистрацию UI-компонентов отслеживает сам
        SetDirtyImpl(true, false);
    }

    void SceneObject::CheckActivity(bool force) noexcept { /// NOLINT (recursion)
        if (!force && !IsDirty()) {
            /// Активность чистого объекта не менялась. Выключенный не спускается к детям, как и в полной ветке ниже
            if (m_hasDirtyChildren && m_isActive) {
                for (auto&& pChild : m_children) {
                    pChild->CheckActivity(false);
                }
            }
            return;
        }

        SR_TRACY_ZONE;

        const bool isActivePrev = m_isActive;
        m_isActive = IsEnabled() && (!m_parent || m_parent->m_isActive);

        /// нет смысла продолжать цепочку, все и так выключено
        if (!m_isActive && m_isActive == isActivePrev) {
            return;
        }

        if (m_isActive != isActivePrev) {
            if (m_isActive) {
                OnEnabled();
            }
            else {
                OnDisabled();
            }
        }

        /// обновляем компоненты
        IComponentable::CheckActivity(force);

        for (auto&& pChild : m_children) {
            pChild->CheckActivity(true);
        }
    }

    void SceneObject::Awake(bool force, bool isPaused) noexcept { /// NOLINT (recursion)
        /// Проверяем на IsEnabled а не на IsActive,
        /// так как если родитель не активен, то метод не вызвался бы.
        if (!IsEnabled()) {
            return;
        }

        if (!force && !IsDirty()) {
            if (m_hasDirtyChildren) {
                for (auto&& pChild : m_children) {
                    pChild->Awake(false, isPaused);
                }
            }
            return;
        }

        SR_TRACY_ZONE;

        IComponentable::Awake(force, isPaused);

        for (auto&& pChild : m_children) {
            pChild->Awake(true, isPaused);
        }
    }

    void SceneObject::Start(bool force) noexcept { /// NOLINT (recursion)
        if (!force && !IsDirty()) {
            if (m_hasDirtyChildren) {
                for (auto&& pChild : m_children) {
                    pChild->Start(false);
                }
                /// Start детей очищает их флаги, но компоненты могли сделать грязным что-то ещё
                UpdateHasDirtyChildren();
            }
            return;
        }

        SR_TRACY_ZONE;

        IComponentable::Start(force);

        for (auto&& pChild : m_children) {
            pChild->Start(true);
        }

        UpdateHasDirtyChildren();
    }

    void SceneObject::OnParentTagChanged() { /// NOLINT (recursion)
        if (m_tag != TagManager::Instance().GetDefaultTag()) {
            return;
        }

        if (!m_parent) {
            return; /// находимся в состоянии загрузки объекта
        }

        if (m_cachedTag == m_parent->m_cachedTag) {
            return;
        }

        m_cachedTag = m_parent->m_cachedTag;

        for (auto&& pChild : m_children) {
            pChild->OnParentTagChanged();
        }
    }

    void SceneObject::OnParentLayerChanged() { /// NOLINT (recursion)
        if (m_layer != LayerManager::GetDefaultLayer()) {
            return;
        }

        if (!m_parent) {
            return; /// находимся в состоянии загрузки объекта
        }

        SRAssert(!m_layer.Empty());

        if (m_cachedLayer == m_parent->m_cachedLayer) {
            return;
        }

        ForEachComponent([](auto&& component) -> bool {
            component.OnBeforeLayerChanged();
            return true;
        });

        m_cachedLayer = m_parent->m_cachedLayer;

        ForEachComponent([](auto&& component) -> bool {
            component.OnLayerChanged();
            return true;
        });

        for (auto&& pChild : m_children) {
            pChild->OnParentLayerChanged();
        }
    }

    void SceneObject::Destroy() {
        SR_TRACY_ZONE;

        if (m_isDestroyed) {
            SRHalt("SceneObject::Destroy() : \"{}\" game object already destroyed!", m_name);
            return;
        }

        m_isDestroyed = true;

        if (GetPrefab()) {
            UnlinkPrefab();
        }

        if (auto&& pParent = GetParent()) {
            pParent->RemoveChild(this);
        }

        UnregisterEntity();

        if (m_scene) {
            m_scene->Remove(DynamicPointerCast<SceneObject>(GetThis()));
            while (!m_children.empty()) {
                if (const auto pParent = (*m_children.begin())->GetParent().Get(); pParent != this) {
                    SRHalt("SceneObject::Destroy() : child has different parent!");
                    m_children.erase(m_children.begin());
                    continue;
                }
                (*m_children.begin())->Destroy();
            }
        }
        else {
            while (!m_children.empty()) {
                auto&& pChild = *m_children.begin();
                if (pChild) {
                    pChild->Destroy();
                }
                else {
                    SRHalt("SceneObject::Destroy() : child is nullptr!");
                    m_children.erase(m_children.begin());
                }
            }

            RemoveComponents();
            DestroyImpl();
        }
    }

    void SceneObject::DestroyImpl() {
        /// это должно быть единственное место,
        /// где мы уничтожаем объект
        GetThis().AutoFree();
    }

    void SceneObject::OnPostLoad() {
        for (auto&& pChild : m_children) {
            pChild->SetParent(StaticPointerCast<SceneObject>(GetThis()));
            /// OnRootRegistered не спускается ниже объекта со своим слоем: дети префаба с явным слоем получают его здесь
            pChild->OnParentLayerChanged();
        }
        Super::OnPostLoad();
    }

    void SceneObject::UpdateRoot() {
        SR_TRACY_ZONE;
        m_root = m_parent ? m_parent->m_root : this;
        for (auto&& pChild : m_children) {
            pChild->UpdateRoot();
        }
    }

    void SceneObject::SetTag(SR_UTILS_NS::StringAtom tag) {
        SRAssert(!tag.Empty());

        if (TagManager::GetDefaultTag() == tag && m_parent) {
            tag = m_parent->GetTag();
        }

        if (tag == m_tag && m_cachedTag == m_tag) {
            return;
        }

        m_cachedTag = m_tag = tag;

        for (auto&& pChild : m_children) {
            pChild->OnParentTagChanged();
        }
    }

    SR_UTILS_NS::EntityIdList SceneObject::GetEntityIdList() const {
        SR_UTILS_NS::EntityIdList list(m_scene->GetEntityController());

        list.Add(GetEntityId());

        for (auto&& pComponent : m_components) {
            list.Add(pComponent->GetEntityId());
        }

        for (auto&& pChild : m_children) {
            list.Add(pChild->GetEntityId());
        }

        return list;
    }

    SceneObject::Ptr SceneObject::Find(uint64_t hashName) const noexcept {
        for (auto&& pChild : m_children) {
            if (pChild->GetName() == hashName) {
                return pChild;
            }
        }

        return SceneObject::Ptr();
    }

    SceneObject::Ptr SceneObject::Find(const String& name) const noexcept {
        return Find(SR_HASH_STR(name));
    }

    bool SceneObject::AddChild(const SceneObject::Ptr& pChild, int32_t index) {
        if (pChild.Get() == this) {
            SRHalt("It is impossible to make the parent a child!");
            return false;
        }

        if (pChild->GetParent()) {
            SRHalt("Child has parent!");
            return false;
        }

        if (Contains(pChild)) {
            SRHalt("This child already exists in this game object!");
            return false;
        }

        if (!pChild->IsEntityRegistered() && m_scene) {
            m_scene->RegisterSceneObject(pChild);
        }

        if (!pChild->SetParent(DynamicPointerCast<SceneObject>(GetThis()))) {
            SR_WARN("SceneObject::AddChild() : failed to set parent!");
            return false;
        }

        if (index < 0 || index >= static_cast<int32_t>(m_children.size())) {
            m_children.emplace_back(pChild);
        }
        else {
            m_children.insert(m_children.begin() + index, pChild);
        }

        pChild->OnParentLayerChanged();
        pChild->OnParentTagChanged();
        pChild->OnAttachedToParent();

        if (m_scene) {
            m_scene->OnChanged();
        }

        if (!IsActive()) {
            /// Если объект был выключен, то сцена не будет вызывать CheckActivity(), так как родитель уже выключен
            /// Значит, нужно вручную вызвать CheckActivity() для дочернего объекта и его дерева
            pChild->SetDirty(true);
            pChild->CheckActivity(false);
        }
        else {
            /// В случае если не активны, то ребенок сам позвонит в SetDirty() и поднимет флаг вверх
            /// А в данном кейсе чтобы сцена знала, что объект изменился, и если у нас дочерний объект был выключен,
            /// то сцена его включит.
            /// Грязным делаем ребёнка, а не себя: иначе Build с force обходит всех наших детей. Флаг ставится напрямую -
            /// ребёнок мог остаться грязным без родителя, и его SetDirty(true) не поднял бы флаг к нам
            pChild->IComponentable::SetDirty(true);
            MarkChildrenDirty(true);
        }

        return true;
    }

    void SceneObject::SetName(const ObjectNameT name) {
        m_name = name;
        if (m_scene) {
            m_scene->OnChanged();
        }
    }

    void SceneObject::SetIdInScene(uint64_t id) {
        m_idInScene = id;
    }

    void SceneObject::SetScene(ScenePtr pScene) {
        SRAssert(!m_scene);
        m_scene = pScene;

        for (auto&& pChild : m_children) {
            pChild->SetScene(pScene);
        }
    }

    bool SceneObject::Contains(const SceneObject::Ptr& pChild) {
        SR_TRACY_ZONE;
        for (auto&& pChildren : m_children) {
            if (pChildren == pChild) {
                return true;
            }
        }
        return false;
    }

    bool SceneObject::SetParent(const SceneObject::Ptr& pParent) {
        if (pParent == m_parent) {
            return false;
        }

        SR_TRACY_ZONE;

        const SceneObject::Ptr pOldParent = m_parent;
        if (pOldParent) {
            LayoutRebuilder::MarkDirty(*pOldParent);
        }
        m_parent = pParent;

        OnParentChanged(pOldParent);

        UpdateRoot();

        if (m_scene) {
            m_scene->OnChanged();
        }

        if (!m_isDestroyed) {
            OnHierarchyChanged();
            LayoutRebuilder::MarkDirty(*this);
        }

        return true;
    }

    void SceneObject::RemoveChild(const SceneObject::Ptr& pChild) {
        SR_TRACY_ZONE;

        pChild->SetParent(nullptr);

        for (uint16_t i = 0; i < m_children.size(); ++i) {
            if (pChild == m_children[i]) {
                m_children.erase(m_children.begin() + i);
                /// Своим компонентам обработка не нужна - только пересборка дерева сцены, раскладки и UI-целей
                MarkChildrenDirty(true);
                return;
            }
        }

        SRHalt("SceneObject {} is not child for {}!", pChild->GetName().c_str(), GetName().c_str());
    }

    void SceneObject::RemoveChildren() {
        SR_TRACY_ZONE;
        while (!m_children.empty()) {
            auto&& pChild = *m_children.begin();
            if (pChild) {
                RemoveChild(pChild);
            }
            else {
                SRHalt("SceneObject::RemoveChildren() : child is nullptr!");
                m_children.erase(m_children.begin());
            }
        }
    }

    void SceneObject::DestroyChildren() {
        SR_TRACY_ZONE;
        while (!m_children.empty()) {
            auto&& pChild = *m_children.begin();
            if (pChild) {
                pChild->Destroy();
            }
            else {
                SRHalt("SceneObject::DestroyChildren() : child is nullptr!");
                m_children.erase(m_children.begin());
            }
        }
    }

    void SceneObject::VerifyAfterLoad(SerializableVerifyContext& context) const noexcept {
        /*for (auto&& pChild : m_children) {
            if (!pChild) {
                context.AddError(SR_FORMAT("Child is nullptr on \"{}\"", GetName().ToStringView()));
            }
            else {
                pChild->VerifyAfterLoad(context);
            }
        }*/
        return Super::VerifyAfterLoad(context);
    }

    void SceneObject::ForEachChild(const SR_HTYPES_NS::Function<void(SceneObject::Ptr&)>& fn) {
        SR_TRACY_ZONE;
        for (auto&& child : m_children) {
            if (child.Valid()) {
                fn(child);
            }
        }
    }

    void SceneObject::ForEachChild(const SR_HTYPES_NS::Function<void(const SceneObject::Ptr&)>& fn) const {
        for (auto&& child : m_children) {
            if (child) {
                fn(child);
            }
        }
    }

    int32_t SceneObject::GetChildIndex(const SceneObject& child) const {
        for (int32_t i = 0; i < m_children.size(); ++i) {
            if (m_children[i] == child.GetThis()) {
                return i;
            }
        }
        return SR_ID_INVALID;
    }

    void SceneObject::OnRootRegistered() {
        SR_TRACY_ZONE;

        for (auto&& pChild : m_children) {
            pChild->OnParentLayerChanged();
        }

        for (auto&& pChild : m_children) {
            pChild->OnParentTagChanged();
        }
    }

    void SceneObject::OnMaskDirty() {
        for (auto&& pComponent : m_components) {
            pComponent->OnMaskDirty();
        }
    }

    void SceneObject::CloneTo(SRClass& clone) const {
        Super::CloneTo(clone);

        SceneObject& sceneObjectClone = static_cast<SceneObject&>(clone);
        sceneObjectClone.m_prefabPropertyOverrides = m_prefabPropertyOverrides;
        sceneObjectClone.m_prefabInfo.isOwner = m_prefabInfo.isOwner;
        sceneObjectClone.m_prefabInfo.pPrefab = m_prefabInfo.pPrefab;
        if (sceneObjectClone.m_prefabInfo.pPrefab) {
            sceneObjectClone.m_prefabInfo.pPrefab->AddUsePoint();
        }

        for (auto&& pChild : sceneObjectClone.m_children) {
            pChild->SetParent(StaticPointerCast<SceneObject>(sceneObjectClone.GetThis()));
        }
    }

    SceneObject::Ptr SceneObject::FindRecursively(StringAtom name) const noexcept {
        SR_TRACY_ZONE;

        for (auto&& pChild : m_children) {
            if (pChild->GetName() == name) {
                return pChild;
            }

            if (const auto pFound = pChild->FindRecursively(name)) {
                return pFound;
            }
        }

        return SceneObject::Ptr();
    }
}
