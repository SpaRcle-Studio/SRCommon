//
// Created by Nikita on 27.11.2020.
//

#ifndef SR_ENGINE_GAME_OBJECT_H
#define SR_ENGINE_GAME_OBJECT_H

#include <Utils/ECS/SceneObject.h>
#include <Utils/ECS/Prefab.h>
#include <Utils/ECS/Transform.h>

#include <Utils/Math/Vector3.h>
#include <Utils/Types/RefPool.h>

namespace SR_UTILS_NS {
    class Transform3D;
    class Transform;
    class Component;

    class SR_COMMON_DLL_API GameObject final : public SceneObject {
        SR_CLASS()
        using Super = SceneObject;
    public:
        using Ptr = SR_HTYPES_NS::Ref<GameObject>;

    public:
        GameObject() = default;
        explicit GameObject(StringAtom name);
        ~GameObject() override;

    public:
        /// SRNew/SRDelete place game objects in this pool
        SR_NODISCARD static SR_HTYPES_NS::RefPool<GameObject>& GetRefPool();

        SR_NODISCARD SceneObjectType GetSceneObjectType() const noexcept override { return SceneObjectType::GameObject; }

        /// @method @evaluate
        SR_NODISCARD const SR_HTYPES_NS::Ref<Transform>& GetTransform() const noexcept;
        SR_NODISCARD const SR_HTYPES_NS::Ref<Transform>& TryGetTransform() const noexcept { return m_transform; }
        /// @method @evaluate
        SR_NODISCARD const SR_HTYPES_NS::Ref<Transform>& GetParentTransform() const noexcept;
        /// @method
        SR_NODISCARD GameObject::Ptr CreateChild(StringAtom name);
        /// @method
        SR_NODISCARD GameObject::Ptr GetOrCreateChild(StringAtom name);

        void OnAttachedToParent() override;
        void SetTransform(const SR_HTYPES_NS::Ref<Transform>& pTransform);

    protected:
        void OnHierarchyChanged() override;

    private:
        /// @property @getter(GetTransform) @setter(SetTransform) @notNull @dontInitNull
        /// @loadCondition(!This.IsPrefabLoadingState())
        SR_HTYPES_NS::Ref<Transform> m_transform;

    };
}

#endif //SR_ENGINE_GAME_OBJECT_H
