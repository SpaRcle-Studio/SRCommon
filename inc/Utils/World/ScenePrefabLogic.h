//
// Created by Monika on 24.12.2022.
//

#ifndef SR_ENGINE_SCENE_PREFAB_LOGIC_H
#define SR_ENGINE_SCENE_PREFAB_LOGIC_H

#include <Utils/World/SceneLogic.h>
#include <Utils/Serialization/Deserializer.h>

namespace SR_WORLD_NS {
    class SR_COMMON_DLL_API ScenePrefabLogic : public SceneLogic {
        SR_CLASS()
        using Super = SceneLogic;
    public:
        using Ptr = SR_HTYPES_NS::Ref<ScenePrefabLogic>;

    public:
        ~ScenePrefabLogic() override;

        void InitLogic() override;
        bool SaveLogic(ISerializer& serializer, const Path& path) override;
        bool LoadLogic(IDeserializer& deserializer, const Path& path) override;

        SR_NODISCARD SceneLogicType GetType() const noexcept override { return SceneLogicType::Prefab; }
        SR_NODISCARD StringAtom GetSceneExtension() const noexcept override { return "prefab"; }
        SR_NODISCARD bool IsAllowedRootSave() const noexcept override { return false; }
        SR_NODISCARD SR_HTYPES_NS::Ref<SceneObject> GetPrefabRoot() const noexcept;

        static bool SaveSOAsPrefab(ISerializer& serializer, const SR_HTYPES_NS::Ref<SceneObject>& pSO);

        void SetCustomSOData(SR_UTILS_NS::RawPointerHolder<IDeserializer> pCustomData);

    private:
        bool LoadSOData(IDeserializer& deserializer);

    private:
        SR_UTILS_NS::RawPointerHolder<IDeserializer> m_pSOCustomData;

    };
}

#endif //SR_ENGINE_SCENE_PREFAB_LOGIC_H
