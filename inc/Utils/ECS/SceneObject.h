//
// Created by Monika on 04.10.2024.
//

#ifndef SR_ENGINE_UTILS_SCENE_OBJECT_H
#define SR_ENGINE_UTILS_SCENE_OBJECT_H

#include <Utils/ECS/EntityController.h>
#include <Utils/ECS/LayerManager.h>
#include <Utils/ECS/IComponentable.h>
#include <Utils/Reflection/Property.h>
#include <Utils/Reflection/Value.h>

namespace SR_UTILS_NS::World {
    class Scene;
}

namespace SR_UTILS_NS {
    class Prefab;

    struct PrefabPropertyOverride {
        EntityId targetId = SR_INVALID_ENTITY_ID;
        Vector<StringAtom> propertyPath;
        Reflection::Value value;
        String objectData;
        bool isPending = false;
    };

    SR_ENUM_NS_CLASS_T(SceneObjectType, int16_t,
        Invalid = -1,
        GameObject = 0,
        Node
    )

    /// @abstract
    class SR_COMMON_DLL_API SceneObject : public IComponentable {
        SR_CLASS()
        using Super = IComponentable;
    public:
        using Ptr = SR_HTYPES_NS::SharedPtr<SceneObject>;
        using ScenePtr = SR_WORLD_NS::Scene*;
        using ObjectNameT = SR_UTILS_NS::StringAtom;
        using ChildrenType = Vector<SceneObject::Ptr>;
        using OriginType = SceneObject;

    public:
        SceneObject();
        explicit SceneObject(StringAtom name);
        ~SceneObject() override;

    public:
        /// @method @evaluate
        SR_NODISCARD SR_FORCE_INLINE StringAtom GetName() const { return m_name; }
        /// @method @evaluate
        SR_NODISCARD SR_FORCE_INLINE bool IsEnabled() const noexcept { return m_isEnabled; }
        SR_NODISCARD SR_FORCE_INLINE uint64_t GetIdInScene() const noexcept { return m_idInScene; }

        SR_NODISCARD SR_FORCE_INLINE ScenePtr GetScenePtr() const override { return m_scene; }

        /// @method @evaluate
        SR_NODISCARD SR_FORCE_INLINE StringAtom GetLayer() const noexcept { return m_cachedLayer; }
        SR_NODISCARD SR_FORCE_INLINE StringAtom GetLocalLayer() const noexcept { return m_layer; }

        SR_NODISCARD SR_FORCE_INLINE SR_UTILS_NS::StringAtom GetTag() const noexcept { return m_cachedTag; }
        SR_NODISCARD SR_FORCE_INLINE SR_UTILS_NS::StringAtom GetLocalTag() const noexcept { return m_tag; }

        SR_NODISCARD SR_FORCE_INLINE const SR_HTYPES_NS::SharedPtr<Prefab>& GetPrefab() const noexcept { return m_prefabInfo.pPrefab; }
        SR_NODISCARD SR_FORCE_INLINE bool IsPrefabOwner() const noexcept { return m_prefabInfo.isOwner; }

        /// @method @evaluate
        SR_NODISCARD SR_FORCE_INLINE const SceneObject::Ptr& GetParent() const noexcept { return m_parent; }
        /// @method @evaluate
        SR_NODISCARD SR_FORCE_INLINE const SceneObject::Ptr& GetRoot() const noexcept { return m_root; }

        SR_NODISCARD SR_FORCE_INLINE bool HasChildren() const { return !m_children.empty(); }
        SR_NODISCARD SR_FORCE_INLINE ChildrenType& GetChildrenRef() { return m_children; }
        SR_NODISCARD SR_FORCE_INLINE const ChildrenType& GetChildrenRef() const { return m_children; }
        SR_NODISCARD SR_FORCE_INLINE ChildrenType GetChildren() const { return m_children; }
        SR_NODISCARD SR_FORCE_INLINE bool IsDestroyed() const noexcept override { return m_isDestroyed; }
        SR_NODISCARD SR_FORCE_INLINE bool IsActive() const noexcept override { return m_isActive && !m_isDestroyed; }

        SR_NODISCARD SceneObject::Ptr Find(uint64_t hashName) const noexcept;
        SR_NODISCARD SceneObject::Ptr Find(const String& name) const noexcept;
        SR_NODISCARD SceneObject::Ptr Find(const std::string_view& name) const noexcept;
        SR_NODISCARD SceneObject::Ptr Find(StringAtom name) const noexcept;
        SR_NODISCARD SceneObject::Ptr FindRecursively(StringAtom name) const noexcept;

        SR_NODISCARD Path GetPrefabPath() const;
        SR_NODISCARD SR_UTILS_NS::EntityIdList GetEntityIdList() const;
        SR_NODISCARD bool IsPrefabLoadingState() const noexcept final { return m_isPrefabLoadingState; }
        SR_NODISCARD int32_t GetChildIndex(const SceneObject& child) const;

        /// @method
        SR_NODISCARD SceneObject::Ptr CloneSceneObject() const;
        /// @method @evaluate
        SR_NODISCARD uint32_t GetHierarchyObjectCount() const;

        SR_NODISCARD bool IsPrefab() const noexcept override { return m_prefabInfo.pPrefab; }
        /// Дети создаются в рантайме (например, пул объектов чанков террейна) и не сохраняются вместе со сценой
        SR_NODISCARD bool IsChildrenTransient() const noexcept {
            return m_isChildrenTransient;
        }
        void SetChildrenTransient(bool value) noexcept {
            m_isChildrenTransient = value;
        }

        SR_NODISCARD virtual SceneObjectType GetSceneObjectType() const noexcept {
            SRHalt("Abstract method called!");
            return SceneObjectType::SceneObjectTypeMAX;
        }

        bool Load(IDeserializer& deserializer) override;
        void Save(ISerializer& serializer) const override;
        void OnEntityIdReplaced(const EntityReplaceMap& replaceMap) override;
        void ApplyPrefabPropertyOverrides(bool pendingOnly = false);

        void SetPrefabPropertyOverride(Entity* pTarget, SRClass* pOwner, const Reflection::Property& property, const Vector<StringAtom>& propertyPath);
        void SetPrefabObjectOverride(Entity* pTarget, SRClass* pObject, const Vector<StringAtom>& propertyPath);
        SR_NODISCARD bool HasPrefabPropertyOverride(const Entity* pTarget, const Vector<StringAtom>& propertyPath) const;
        bool RevertPrefabPropertyOverride(Entity* pTarget, const Vector<StringAtom>& propertyPath);
        SceneObject* GetPrefabOwner() noexcept;
        const SceneObject* GetPrefabOwner() const noexcept;

        /// @method
        void SetEnabled(bool value);

        /// @method
        void SetName(StringAtom name);
        /// @method
        void SetTag(StringAtom tag);
        /// @method
        void SetLayer(StringAtom layer);

        /// @method
        bool MoveToTree(const SceneObject::Ptr& destination);
        void RemoveChild(const SceneObject::Ptr& pChild);
        bool AddChild(const SceneObject::Ptr& pChild, int32_t index = SR_ID_INVALID);
        void ForEachChild(const SR_HTYPES_NS::Function<void(SceneObject::Ptr&)>& fn);
        void ForEachChild(const SR_HTYPES_NS::Function<void(const SceneObject::Ptr&)>& fn) const;
        /// @method
        bool SetParent(const SceneObject::Ptr& parent);
        bool Contains(const SceneObject::Ptr& pChild);
        void SetIdInScene(uint64_t id);
        void SetScene(ScenePtr pScene);
        void SetPrefab(const SR_HTYPES_NS::SharedPtr<Prefab>& pPrefab, bool isOwner);

        void UnlinkPrefab();
        void RemoveChildren();
        void DestroyChildren();

        void VerifyAfterLoad(SerializableVerifyContext& context) const noexcept override;

        /// Вызывает OnAttached у компонентов загруженных через LoadComponent
        bool PostLoad(bool force) override;
        void Awake(bool force, bool isPaused) noexcept override;
        void Start(bool force) noexcept override;
        void CheckActivity(bool force) noexcept override;
        bool SetDirty(bool value) override;

        /// Ставит объект на очередь уничтожения, если есть сцена. Если сцены нет - сразу уничтожает.
        /// @method
        void Destroy();

        virtual void OnParentChanged(const SceneObject::Ptr& pOldParent) { }

        virtual void OnEnabled() { }
        virtual void OnDisabled() { }

        /// Освобождает память объекта
        void DestroyImpl();

        void CloneTo(SRClass& clone) const override;
        void OnPostLoad() override;
        void OnRootRegistered();

        void OnMaskDirty();

    protected:
        virtual void OnHierarchyChanged() { }
        void UpdateRoot();

    private:
        /// targetsDirty = false - изменение не меняет состав и порядок UI-целей (UIInputRouter), например включение объекта
        bool SetDirtyImpl(bool dirty, bool targetsDirty);
        /// Сам объект не грязный, но фазы Build должны дойти до его грязных потомков. Поднимается до корня
        void MarkChildrenDirty(bool targetsDirty);
        void UpdateHasDirtyChildren();

        void OnParentLayerChanged();
        void OnParentTagChanged();

        virtual void OnAttachedToParent() { }

        Entity* FindPrefabEntity(EntityId sourceId) noexcept;

    private:
        struct PrefabInfo {
            SR_HTYPES_NS::SharedPtr<Prefab> pPrefab;
            bool isOwner = false;
        } m_prefabInfo;

        SceneObject::Ptr m_root;
        SceneObject::Ptr m_parent;

        bool m_isActive = false;
        bool m_isDestroyed = false;
        bool m_isPrefabLoadingState = false;
        bool m_isChildrenTransient = false;
        /// Грязный объект помечает предков только этим флагом, а не их m_dirty: иначе Build с force обходил бы
        /// всё поддерево предка, а не только поддерево грязного объекта
        bool m_hasDirtyChildren = false;
        Vector<PrefabPropertyOverride> m_prefabPropertyOverrides;

        StringAtom m_cachedLayer;
        StringAtom m_cachedTag;

        ScenePtr m_scene = nullptr;
        SRHashType m_idInScene = SRInvalidHash;

    private:
        /// @property @setter(SetTag) @hidden @dontSaveTags(Inspector) @defaultValue(SR_UTILS_NS::TagManager::GetDefaultTag())
        /// @loadCondition(!This.IsPrefabLoadingState())
        StringAtom m_tag;
        /// @loadCondition(!This.IsPrefabLoadingState())
        /// @property @setter(SetName) @hidden @dontSaveTags(Inspector)
        StringAtom m_name;
        /// @property @condition(!This.IsPrefab() && !This.IsChildrenTransient()) @hidden @dontSaveTags(Inspector)
        /// @loadCondition(!This.IsPrefab())
        Vector<SceneObject::Ptr> m_children;
        /// @property @setter(SetEnabled) @hidden @dontSaveTags(Inspector)
        /// @loadCondition(!This.IsPrefabLoadingState())
        bool m_isEnabled = true;
        /// @property @setter(SetLayer) @hidden @dontSaveTags(Inspector)
        /// @loadCondition(!This.IsPrefabLoadingState())
        StringAtom m_layer = LayerManager::GetDefaultLayer();

        /// @virtualProperty(prefab) @dontLoad @getter(GetPrefabPath) @hidden @dontSaveTags(Inspector)
        /// @condition(This.IsPrefab() && This.m_prefabInfo.isOwner)
        SR_VIRTUAL_PROPERTY;

    };
}

#endif //SR_ENGINE_UTILS_SCENE_OBJECT_H
