//
// Created by Monika on 01.10.2026.
//

#include <Utils/Common/RaycastHit.h>
#include <Utils/ECS/SceneObject.h>
#include <Utils/ECS/Component.h>
#include <Utils/ECS/TagManager.h>

#include <Codegen/RaycastHit.generated.hpp>

namespace SR_UTILS_NS {
    void LayerMask::ExcludeTag(StringAtom tag) {
        mask &= ~TagManager::Instance().TagToMask(tag);
    }

    SR_HTYPES_NS::Ref<Entity> RayCastHit::GetEntity() const {
        return SR_HTYPES_NS::Ref<Entity>(static_cast<Entity*>(pHandlerEntity));
    }

    SR_HTYPES_NS::Ref<Component> RayCastHit::GetComponent() const {
        return GetEntity().DynamicCast<Component>();
    }

    SR_HTYPES_NS::Ref<SceneObject> RayCastHit::GetSceneObject() const {
        if (auto&& pComponent = GetComponent()) {
            return pComponent->GetSceneObject();
        }
        return nullptr;
    }
}