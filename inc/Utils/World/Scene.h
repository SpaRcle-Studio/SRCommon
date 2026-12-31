//
// Created by Nikita on 30.11.2020.
//

#ifndef SR_ENGINE_SCENE_H
#define SR_ENGINE_SCENE_H

#include <Utils/ECS/IComponentable.h>

#include <Utils/Types/StringAtom.h>
#include <Utils/Types/Vector.h>
#include <Utils/Types/FlatHashMap.h>
#include <Utils/Types/Queue.h>

#include <Utils/World/SceneLogicType.h>
#include <Utils/World/CameraData.h>
#include <Utils/World/ISceneModule.h>

namespace SR_UTILS_NS {
    class SceneObject;
    class Prefab;
    class EntityController;
    class Component;
    class GameObject;
}

namespace SR_HTYPES_NS {
    class RawMesh;
}

namespace SR_WORLD_NS {
    class SceneLogic;
    class SceneUpdater;

    /// @noCopyable @noMovable
    class SR_COMMON_DLL_API Scene : public SR_UTILS_NS::IComponentable {
        SR_CLASS()
    public:
        using Ptr = SR_HTYPES_NS::Ref<Scene>;
        using SceneLogicPtr = SR_HTYPES_NS::Ref<SceneLogic>;
        using Super = SR_UTILS_NS::IComponentable;
        using SceneObjectPtr = SR_HTYPES_NS::Ref<SceneObject>;
        using SceneObjects = Vector<SceneObjectPtr>;
        using GameObjectPtr = SR_HTYPES_NS::Ref<GameObject>;

        static const StringView RuntimeScenePath;
        static const StringView NewScenePath;
        static const StringView NewPrefabPath;

    public:
        Scene();
        ~Scene() override;

    public:
        static Scene::Ptr CreateEmptyScene();
        static Scene::Ptr NewScene(const Path& path, SceneLogicType type);
        static Scene::Ptr NewScene(SceneLogicType type);
        static Scene::Ptr LoadScene(const Path& path);
        static bool PlayScene(const Path& path);

        void Init();
        void Prepare();

        bool SaveScene();
        bool SaveSceneAt(const Path& path);
        bool Destroy();
        bool SetDirty(bool dirty) override;

        void SetPath(const Path& path);
        void SetEditorMode(bool isEditorMode) { m_isEditorMode = isEditorMode; }

    public:
        SR_NODISCARD String GetName() const;
        SR_NODISCARD const Path& GetPath() const { return m_path; }
        SR_NODISCARD Path GetAbsPath() const;
        SR_NODISCARD bool IsPrefab() const noexcept override;
        SR_NODISCARD SR_INLINE SceneUpdater* GetSceneUpdater() const { return m_sceneUpdater; }
        /// @method @evaluate
        SR_NODISCARD bool IsUIInputConsumed() const;
        SR_NODISCARD SceneLogicPtr GetLogicBase() const;
        SR_NODISCARD const SR_HTYPES_NS::Ref<SR_UTILS_NS::EntityController>& GetEntityController() const;
        SR_NODISCARD ISceneModule* GetModule(StringView name) const;

        /// Запущена ли сцена, в том числе при видимом редакторе и на паузе
        SR_NODISCARD virtual bool IsPlayingMode() const { return m_isPlayingMode; }
        void SetPlayingMode(bool isPlaying) { m_isPlayingMode = isPlaying; }
        /// Пауза, включённая пользователем. В кадр покадрового шага снята
        SR_NODISCARD virtual bool IsPausedMode() const { return m_isPausedMode; }
        void SetPausedMode(bool paused) { m_isPausedMode = paused; }
        SR_NODISCARD bool IsEditorMode() const;

        SceneObjects& GetRootSceneObjects();
        bool MoveRootSceneObject(const SceneObjectPtr& pSO, int32_t index);

        SceneObjectPtr FindByComponent(const String& name);
        SceneObjectPtr Find(const String& name);
        SceneObjectPtr Find(const char* name);
        SceneObjectPtr Find(uint64_t hashName);
        SceneObjectPtr Find(SR_UTILS_NS::StringAtom name);

        /// @method
        void RegisterSceneObject(const SR_HTYPES_NS::Ref<SceneObject>& pSO);

        void SetModule(StringView name, ISceneModule* pModule);

        /// Реестр активных компонентов по типу: для компонентов, которых ищут по сцене без обхода объектов
		/// Компонент регистрирует себя сам (OnEnable, снимается в OnDisable/OnDestroy);
        /// правила выбора ("один на сцену", "ближайший к точке") - у самого компонента. Порядок - порядок регистрации
        void RegisterActiveComponent(StringAtom typeName, SR_UTILS_NS::Component* pComponent);
        void UnregisterActiveComponent(StringAtom typeName, SR_UTILS_NS::Component* pComponent);
        SR_NODISCARD const Vector<SR_UTILS_NS::Component*>& GetActiveComponents(StringAtom typeName) const noexcept;

        template<typename T> void RegisterActiveComponent(T* pComponent) {
            RegisterActiveComponent(T::GetClassStaticName(), pComponent);
        }
        template<typename T> void UnregisterActiveComponent(T* pComponent) {
            UnregisterActiveComponent(T::GetClassStaticName(), pComponent);
        }
        template<typename T> SR_NODISCARD const Vector<SR_UTILS_NS::Component*>& GetActiveComponents() const noexcept {
            return GetActiveComponents(T::GetClassStaticName());
        }
        template<typename T> SR_NODISCARD T* GetActiveComponent() const noexcept {
            auto&& components = GetActiveComponents(T::GetClassStaticName());
            return components.empty() ? nullptr : static_cast<T*>(components.front());
        }

        /// Сдвиг начала координат: корневые 3D-объекты переезжают на -delta, затем OnOriginShifted(delta)
        /// получают модули сцены (физика) и все компоненты. Абсолютную позицию начала хранит FloatingOrigin
        void ShiftOrigin(const SR_MATH_NS::FVector3& delta);

        /// @method
        virtual SR_HTYPES_NS::Ref<SceneObject> InstanceFromFile(const SR_UTILS_NS::Path& path);
        virtual SR_HTYPES_NS::Ref<SceneObject> Instance(SR_HTYPES_NS::RawMesh* rawMesh);

        /// @method
        virtual SR_HTYPES_NS::Ref<GameObject> FindOrInstanceGameObject(SR_UTILS_NS::StringAtom name);
        /// @method
        virtual SR_HTYPES_NS::Ref<GameObject> InstanceGameObject(SR_UTILS_NS::StringAtom name);

        /// @method @evaluate
        virtual SR_HTYPES_NS::Ref<GameObject> GetMainCamera() const;

        IComponentable::ScenePtr GetScenePtr() const override { return const_cast<ScenePtr>(this); }

        SR_NODISCARD float_t GetSpeed() const { return m_speed; }
        void SetSpeed(float_t speed) { m_speed = speed; }

    public:
        bool Remove(const SceneObjectPtr& gameObject);
        void Remove(const SR_HTYPES_NS::Ref<Component>& pComponent);

        void OnChanged();
        SR_NODISCARD uint64_t GetHierarchyRevision() const noexcept { return m_hierarchyRevision; }

        bool Reload();

        void OnPostLoad() override;

    private:
        void RegisterSceneObjectImpl(const SceneObjectPtr& pSO);
        void ProcessNewSO(const SceneObjectPtr& pSO);
        void NotifyOriginShifted(SceneObject& object, const SR_MATH_NS::FVector3& delta);

    private:
        mutable EntityReplaceMap m_registerEntityIdReplaceCache;
        mutable SR_HTYPES_NS::FlatHashMap<const void*, Vector<Entity*>> m_registerEntityCache;

        SceneUpdater* m_sceneUpdater = nullptr;

        float_t m_speed = 1.f;

        bool m_isEditorMode = false;
        bool m_isPlayingMode = false;
        bool m_isPausedMode = false;
        bool m_isInitialized = false;
        bool m_isPreDestroyed = false;
        bool m_isDestroyed = false;

        std::atomic<bool> m_isHierarchyChanged = false;
        std::atomic<uint64_t> m_hierarchyRevision = 0;

        Queue<uint64_t> m_freeObjIndices;
        Queue<SceneObjectPtr> m_newQueue;
        Vector<SceneObjectPtr> m_deleteQueue;

        Vector<SR_HTYPES_NS::Ref<Component>> m_destroyedComponents;

        Path m_path;

        SceneObjects m_sceneObjects;

        SR_HTYPES_NS::Ref<SR_UTILS_NS::EntityController> m_pEntityController;
        Map<StringAtom, ISceneModule*> m_modules;
        SR_HTYPES_NS::FlatHashMap<StringAtom, Vector<SR_UTILS_NS::Component*>> m_activeComponents;

    private:
        /// @property
        SR_HTYPES_NS::Ref<SceneLogic> m_logic;
        /// @property @getter(GetRootSceneObjects)
        /// @condition(This.m_logic && This.m_logic->IsAllowedRootSave())
        SceneObjects m_root;

    };
}

#endif //SR_ENGINE_SCENE_H
