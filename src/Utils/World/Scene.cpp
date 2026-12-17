//
// Created by Nikita on 30.11.2020.
//

#include <Utils/World/Scene.h>

#include <Utils/World/Region.h>
#include <Utils/World/Chunk.h>
#include <Utils/World/SceneAllocator.h>
#include <Utils/World/SceneLogic.h>
#include <Utils/World/SceneCubeChunkLogic.h>
#include <Utils/World/SceneDefaultLogic.h>
#include <Utils/World/SceneUpdater.h>
#include <Utils/World/ScenePrefabLogic.h>
#include <Utils/Types/RawMesh.h>
#include <Utils/ECS/Component.h>
#include <Utils/ECS/GameObject.h>
#include <Utils/Debug.h>
#include <Utils/Platform/Platform.h>
#include <Utils/Serialization/SRASerialization.h>
#include <Utils/FileSystem/FileSystem.h>
#include <Utils/FileSystem/VFS.h>
#include <Utils/Events/Broadcaster.h>

#include <Enum/SceneLogicType.hpp>

#include <Codegen/Scene.generated.hpp>

namespace SR_WORLD_NS {
    const StringView Scene::RuntimeScenePath = "Scenes/Runtime-cache-scene";
    const StringView Scene::NewScenePath = "Scenes/New-cache-scene";
    const StringView Scene::NewPrefabPath = "Scenes/New-cache-prefab";

    bool Scene::IsUIInputConsumed() const {
        return m_sceneUpdater && m_sceneUpdater->IsUIInputConsumed();
    }

    Scene::Scene()
        : Super()
        , m_sceneUpdater(new SR_WORLD_NS::SceneUpdater(this))
        , m_pEntityController(SR_UTILS_NS::EntityController::MakeShared())
    { }

    Scene::~Scene() {
        SRAssert(m_isDestroyed || !m_isInitialized);

        if (m_isInitialized && Debug::Instance().GetLevel() >= Debug::Level::Low) {
            SR_LOG("Scene::~Scene() : free \"" + GetName() + "\" scene pointer...");
        }

        SRAssert(m_newQueue.empty());
        SRAssert(m_deleteQueue.empty());
        SRAssert(m_destroyedComponents.empty());
        SRAssert(m_freeObjIndices.size() == m_sceneObjects.size());

        SR_SAFE_DELETE_PTR(m_sceneUpdater);

        if (IsEntityRegistered()) {
            m_pEntityController->Unregister(GetEntityId());
        }
        m_pEntityController.AutoFree();
    }

    Scene::Ptr Scene::CreateEmptyScene() {
        if (Debug::Instance().GetLevel() >= Debug::Level::High) {
            SR_LOG("Scene::CreateEmptyScene() : creating empty scene...");
        }

        auto&& pScene = SceneAllocator::Instance().Allocate();

        if (!pScene) {
            SR_ERROR("Scene::CreateEmptyScene() : failed to allocate scene!");
            return nullptr;
        }

        return pScene;
    }

    GameObject::Ptr Scene::InstanceGameObject(SR_UTILS_NS::StringAtom name) {
        if (Debug::Instance().GetLevel() >= Debug::Level::High) {
            SR_LOG("Scene::InstanceGameObject() : instance \"{}\" game object at \"{}\" scene.", name, GetName());
        }

        const GameObject::Ptr pGameObject = SRNew<GameObject>();
        pGameObject->SetName(name);

        RegisterSceneObject(StaticPointerCast<SceneObject>(pGameObject));

        return pGameObject;
    }

    GameObject::Ptr Scene::FindOrInstanceGameObject(SR_UTILS_NS::StringAtom name) {
        if (auto&& pFound = DynamicPointerCast<GameObject>(Find(name))) {
            return pFound;
        }

        return InstanceGameObject(name);
    }

    void Scene::SetPath(const Path& path) {
        m_path = path;
        SRAssert(!m_path.IsAbs());
    }

    Scene::Ptr Scene::NewScene(SceneLogicType type) {
        auto&& scenePath = CoreResLoader::GetCachePath().Concat(SR_WORLD_NS::Scene::NewScenePath).ConcatExt("scene");

        uint64_t index = 0;
        while (scenePath.IsExists()) {
            scenePath = SR_FORMAT("{}-{}.scene", CoreResLoader::GetCachePath().Concat(SR_WORLD_NS::Scene::NewScenePath), index);
            ++index;
        }

        return NewScene(scenePath, type);
    }

    Scene::Ptr Scene::NewScene(const Path& path, SceneLogicType type) {
        if (Debug::Instance().GetLevel() > Debug::Level::None) {
            SR_LOG("Scene::New() : creating new scene...");
        }

        if (type != SceneLogicType::Prefab) {
            static const Path templateScene = "Engine/Scenes/template.scene";
            if (CoreResLoader::GetResPath().Concat(templateScene).IsFile()) {
                if (CoreResLoader::GetResPath().Concat(templateScene).Copy(path)) {
                    return LoadScene(path);
                } else {
                    SR_ERROR("Scene::NewScene() : failed to copy template scene \"{}\" to \"{}\"", templateScene, path);
                }
            }
        }

        auto&& pLogic = SR_UTILS_NS::Factory::Instance().Create<SceneLogic>("Scene{}Logic"_format(type));
        if (!pLogic) {
            SR_ERROR("Scene::New() : failed to create scene logic! Type: {}", type);
            return Scene::Ptr();
        }

        auto&& pScene = SceneAllocator::Instance().Allocate();

        if (!pScene) {
            SR_ERROR("Scene::New() : failed to allocate scene!");
            return Scene::Ptr();
        }

        SRAssert(!path.IsAbs());

        pScene->SetPath(path);
        pScene->m_logic = pLogic;
        pLogic->SetScene(pScene);

        return pScene;
    }

    Scene::Ptr Scene::LoadScene(const Path& path) {
        SR_TRACY_ZONE;

        if (Debug::Instance().GetLevel() > Debug::Level::None) {
            SR_LOG("Scene::Load() : loading scene...\n\tPath: {}", path);
        }

        static auto&& destroySceneFn = [](Scene::Ptr& pScene) {
            pScene.AutoFree([](SR_WORLD_NS::Scene* pScene, SR_HTYPES_NS::RefControlBlock* pControl) {
                pScene->Destroy();
                pControl->DeleteObject();
            });
        };

        auto&& pScene = SceneAllocator::Instance().Allocate();

        if (!pScene) {
            SR_ERROR("Scene::Load() : failed to allocate scene!");
            return Scene::Ptr();
        }

        pScene->SetPath(path);

        SRADeserializer deserializer;
        if (!deserializer.LoadFromFile(path)) {
            SR_ERROR("Scene::Load() : failed to load scene!\n\tPath: {}", pScene->GetPath());
            destroySceneFn(pScene);
            return Scene::Ptr();
        }

        pScene->Load(deserializer);

        if (!pScene->IsEntityRegistered()) {
            const EntityId entityId = pScene->GetEntityId();
            pScene->SetEntityId(SR_ID_INVALID);
            pScene->GetEntityController()->Register(StaticPointerCast<Entity>(pScene), entityId);
        }

        if (!pScene->m_logic || !pScene->m_logic->LoadLogic(deserializer, pScene->GetPath())) {
            SR_ERROR("Scene::Load() : failed to load scene logic!");
            destroySceneFn(pScene);
            return Scene::Ptr();
        }

        return pScene;
    }

    bool Scene::Destroy() {
        SR_TRACY_ZONE;

        if (m_isDestroyed) {
            SR_ERROR("Scene::Destroy() : scene \"" + GetName() + "\" already destroyed!");
            return false;
        }

        m_isPreDestroyed = true;

        RemoveComponents();

        m_logic.AutoFree([](SceneLogic* pLogic, SR_HTYPES_NS::RefControlBlock* pControl) {
            pLogic->Destroy();
            pControl->DeleteObject();
        });

        if (Debug::Instance().GetLevel() > Debug::Level::None) {
            const uint64_t count = m_sceneObjects.size() - m_freeObjIndices.size();
            SR_LOG("Scene::Destroy() : complete unloading!");
            SR_LOG("Scene::Destroy() : destroying \"" + GetName() + "\" scene contains "+ std::to_string(count) +" game objects...");
        }

        for (const auto pObject : GetRootSceneObjects()) { // NOLINT нужно удалять только по копии
            pObject->Destroy();
        }

        if (m_isInitialized) {
            Prepare();
        }

        if (m_sceneObjects.size() != m_freeObjIndices.size()) {
            SRHalt("Scene::Destroy() : after destroying the root objects, "
                                       "there are {} objects left!", m_sceneObjects.size() - m_freeObjIndices.size());
        }

        m_isDestroyed = true;
        m_isHierarchyChanged = true;

        if (Debug::Instance().GetLevel() > Debug::Level::None) {
            SR_LOG("Scene::Destroy() : scene successfully destroyed!");
        }

        return true;
    }

    Scene::SceneObjects& Scene::GetRootSceneObjects() {
        SR_TRACY_ZONE;

        if (!m_isHierarchyChanged) {
            return m_root;
        }

        for (auto pIt = m_root.begin(); pIt != m_root.end(); ) {
            if (!*pIt || (*pIt)->GetParent() || (*pIt)->IsDestroyed()) {
                pIt = m_root.erase(pIt);
            }
            else {
                ++pIt;
            }
        }

        for (auto&& gameObject : m_sceneObjects) {
            if (!gameObject) {
                continue;
            }

            bool isAlreadyAdded = false;
            for (auto&& pRoot : m_root) {
                if (pRoot == gameObject) {
                    isAlreadyAdded = true;
                    break;
                }
            }
            if (!gameObject->GetParent() && !isAlreadyAdded) {
                m_root.emplace_back(gameObject);
            }
        }

        m_isHierarchyChanged = false;

        return m_root;
    }

    bool Scene::MoveRootSceneObject(const SceneObjectPtr& pSO, int32_t index) {
        if (!pSO || pSO->GetParent()) {
            return false;
        }

        auto&& root = GetRootSceneObjects();
        auto&& pIt = std::find(root.begin(), root.end(), pSO);
        if (pIt == root.end()) {
            return false;
        }

        root.erase(pIt);
        if (index < 0 || index >= static_cast<int32_t>(root.size())) {
            root.emplace_back(pSO);
        }
        else {
            root.insert(root.begin() + index, pSO);
        }
        SetDirty(true);
        m_sceneUpdater->InvalidateUIInput(*pSO, true);
        return true;
    }

    SceneObject::Ptr Scene::FindByComponent(const String& name) {
        for (auto&& pObject : m_sceneObjects) {
            if (pObject->ContainsComponent(name)) {
                return pObject;
            }
        }

        return SceneObject::Ptr();
    }

    void Scene::OnChanged() {
        m_isHierarchyChanged = true;
        ++m_hierarchyRevision;
    }

    bool Scene::SaveScene() {
        SR_TRACY_ZONE;
        return SaveSceneAt(m_path);
    }

    bool Scene::SaveSceneAt(const Path& path) {
        SR_TRACY_ZONE;
        SR_INFO("Scene::SaveAt() : saving scene...\n\tPath: {}", path);

        if (m_path.GetExtensionView() != path.GetExtensionView()) {
            SR_ERROR("Scene::SaveAt() : different extensions!\n\tSave path: {}\n\tScene path: {}", path, m_path);
            return false;
        }

        Broadcaster::Instance().Broadcast(Events::EVENT_ON_BEFORE_SCENE_SAVE_ID);

        SRASerializer serializer;
        serializer.SetUseTabs(true);
        Save(serializer);

        if (!m_logic->SaveLogic(serializer, path)) {
            SR_ERROR("Scene::SaveAt() : failed to save scene logic!");
            return false;
        }

        /// Сцену могут читать другие процессы движка: файл не должен быть виден записанным наполовину
        const Path dataPath = m_logic->GetSceneDataPath(path);
        if (!VFS::Instance().WriteFileAtomic(dataPath.ToStringView(), serializer.ToStringBase())) {
            SR_ERROR("Scene::SaveAt() : failed to save scene!\n\tPath: {}", dataPath);
            return false;
        }

        return true;
    }

    bool Scene::Remove(const SceneObjectPtr& gameObject) {
        SRAssert(!m_isDestroyed);

        m_deleteQueue.emplace_back(gameObject);

        const uint64_t idInScene = gameObject->GetIdInScene();

        if (idInScene >= m_sceneObjects.size()) {
            for (auto pIt = m_newQueue.begin(); pIt != m_newQueue.end(); ++pIt) {
                if (*pIt == gameObject) {
                    m_newQueue.erase(pIt);

                    SetDirty(true);
                    OnChanged();

                    return true;
                }
            }

            SRHalt("Scene::Remove() : invalid game object id!");
            return false;
        }

        if (m_sceneObjects.at(idInScene) != gameObject) {
            SRHalt("Scene::Remove() : game objects do not match!");
            return false;
        }

        m_sceneObjects.at(idInScene) = SceneObject::Ptr();
        m_freeObjIndices.emplace_back(idInScene);

        SetDirty(true);
        OnChanged();

        return true;
    }

    SceneObject::Ptr Scene::Instance(SR_HTYPES_NS::RawMesh*) {
        SRHalt("Method isn't implemented!");
        return SceneObject::Ptr();
    }

    SceneObject::Ptr Scene::InstanceFromFile(const SR_UTILS_NS::Path& path) {
        if (path.GetExtensionView() == Prefab::GetMetaStatic()->GetExtension()) {
            if (auto&& pPrefab = CoreResLoader::Load<Prefab>(path)) {
                auto&& pInstanced = pPrefab->Instance(this);
                pPrefab->CheckResourceUsage();
                return pInstanced;
            }

            return SceneObject::Ptr();
        }

        if (auto&& raw = CoreResLoader::Load<SR_HTYPES_NS::RawMesh>(path)) {
            SceneObject::Ptr root = Instance(raw.Get());

            if (raw->GetCountUses() == 0) {
                raw->Destroy();
            }

            return root;
        }

        return SceneObject::Ptr();
    }

    bool Scene::Reload() {
        SR_INFO("Scene::Reload() : reload scene...");
        return m_logic->Reload();
    }

    void Scene::OnPostLoad() {
        SR_TRACY_ZONE;

        if (m_logic) {
            m_logic->SetScene(this);
        }

        for (auto&& pObject : m_root) {
            if (SRVerify2(pObject, "Scene::OnPostLoad() : invalid root object!")) {
                RegisterSceneObject(pObject);
            }
        }

        Super::OnPostLoad();
    }

    SceneObject::Ptr Scene::Find(uint64_t hashName) {
        for (auto&& pObject : m_sceneObjects) {
            /// блокировать объекты не нужно, так как уничтожиться они могут только из сцены
            /// Но стоит предусмотреть защиту от одновременного изменения имени
            if (pObject && pObject->GetName() == hashName) {
                return pObject;
            }
        }

        return SceneObject::Ptr();
    }

    Scene::SceneObjectPtr Scene::Find(SR_UTILS_NS::StringAtom name) {
        return Find(name.GetHash());
    }

    SceneObject::Ptr Scene::Find(const String& name) {
        return Find(SR_HASH_STR(name));
    }

    SceneObject::Ptr Scene::Find(const char* name) {
        return Find(SR_UTILS_NS::StringAtom(name));
    }

    String Scene::GetName() const {
        return m_path.GetBaseName();
    }

    bool Scene::IsPrefab() const noexcept {
        return DynamicPointerCast<ScenePrefabLogic>(m_logic);
    }

    void Scene::RegisterSceneObject(const Scene::SceneObjectPtr& pSO) {
        SR_TRACY_ZONE;

        SRAssert2(m_registerEntityCache.empty(), "Scene::RegisterSceneObject() : cache is not empty!");

        RegisterSceneObjectImpl(pSO);
        pSO->SetScene(this);

        pSO->OnRootRegistered();

        EntityController& entityController = *GetEntityController();

        for (const auto& entities : m_registerEntityCache | std::views::values) {
            m_registerEntityIdReplaceCache.clear();

            for (auto&& pEntity : entities) {
                const EntityId oldEntityId = pEntity->GetEntityId();
                pEntity->SetEntityId(SR_ID_INVALID);
                const EntityId newEntityId = entityController.Register(pEntity, oldEntityId);

                if (oldEntityId != SR_ID_INVALID) {
                    m_registerEntityIdReplaceCache[oldEntityId] = newEntityId;
                }
            }

            if (!m_registerEntityIdReplaceCache.empty()) {
                for (auto&& pEntity : entities) {
                    pEntity->OnEntityIdReplaced(m_registerEntityIdReplaceCache);
                }
            }
        }

        m_registerEntityCache.clear();
    }

    void Scene::RegisterSceneObjectImpl(const Scene::SceneObjectPtr& pSO) {
        SR_TRACY_ZONE;

        SRAssert2(!m_isPreDestroyed, "Scene::RegisterSceneObjectImpl() : scene is pre destroyed!");
        SRAssert2(!pSO->GetScene(), "Scene::RegisterSceneObjectImpl() : object already registered!");
        SRAssert2(!pSO->IsEntityRegistered(), "Scene::RegisterSceneObjectImpl() : entity already registered!");

        if (m_isInitialized) {
            m_newQueue.emplace_back(pSO);
        }
        else {
            ProcessNewSO(pSO);
        }

        const SceneObject* pPrefabOwner = pSO->GetPrefabOwner();
        m_registerEntityCache[pPrefabOwner].emplace_back(static_cast<Entity*>(const_cast<SceneObject*>(pSO.Get())));
        for (auto&& pComponent : pSO->GetComponents()) {
            m_registerEntityCache[pPrefabOwner].emplace_back(static_cast<Entity*>(const_cast<Component*>(pComponent.Get())));
        }

        for (auto&& pChild : pSO->GetChildrenRef()) {
            RegisterSceneObjectImpl(pChild);
        }

        SetDirty(true);
        OnChanged();
    }

    void Scene::Prepare() {
        SR_TRACY_ZONE;

        SRAssert2(m_isInitialized, "Scene::Prepare() : scene is not initialized!");

        if (auto&& pLogic = GetLogicBase()) {
            pLogic->Prepare();
        }

        if (!m_deleteQueue.empty() || !m_newQueue.empty() || !m_destroyedComponents.empty()) {
            SetDirty(true);
            OnChanged();
        }

        if (m_isPreDestroyed) {
            while (!m_newQueue.empty()) {
                /// Destroy removes the object from the queue
                if (const SceneObjectPtr pSO = m_newQueue.front()) {
                    pSO->Destroy();
                }
                else {
                    m_newQueue.pop_front();
                }
            }
        } 
        else {
            for (auto&& pSO : m_newQueue) {
                ProcessNewSO(pSO);
            }
        }

        m_newQueue.clear();

        /// Destruction callbacks may add new elements to both queues
        for (SizeType i = 0; i < m_deleteQueue.size(); ++i) {
            const SceneObjectPtr pSO = m_deleteQueue[i];
            pSO->RemoveComponents();
        }

        for (SizeType i = 0; i < m_destroyedComponents.size(); ++i) {
            const Component::Ptr pComponent = m_destroyedComponents[i];
            pComponent->OnDestroy();
        }

        m_destroyedComponents.clear();

        for (SizeType i = 0; i < m_deleteQueue.size(); ++i) {
            const SceneObjectPtr pSO = m_deleteQueue[i];
            pSO->DestroyImpl();
        }

        m_deleteQueue.clear();
    }

    void Scene::Remove(const Component::Ptr& pComponent) {
        m_destroyedComponents.emplace_back(pComponent);
    }

    Scene::SceneLogicPtr Scene::GetLogicBase() const {
        return m_logic;
    }

    bool Scene::SetDirty(bool dirty) {
        m_sceneUpdater->SetDirty();
        return IComponentable::SetDirty(dirty);
    }

    void Scene::Init() {
        if (m_logic) {
            m_logic->InitLogic();
        }

        m_isInitialized = true;
    }

    void Scene::ProcessNewSO(const Scene::SceneObjectPtr &pSO) {
        const uint64_t id = m_freeObjIndices.empty() ? m_sceneObjects.size() : m_freeObjIndices.front();

        pSO->SetIdInScene(id);

        if (m_freeObjIndices.empty()) {
            m_sceneObjects.emplace_back(pSO);
        }
        else {
            m_sceneObjects[m_freeObjIndices.front()] = pSO;
            m_freeObjIndices.pop_front();
        }
    }

    const SR_HTYPES_NS::Ref<SR_UTILS_NS::EntityController>& Scene::GetEntityController() const {
        return m_pEntityController;
    }

    bool Scene::IsEditorMode() const {
        return m_isEditorMode;
    }

    Scene::GameObjectPtr Scene::GetMainCamera() const {
        return nullptr;
    }

    bool Scene::PlayScene(const Path& path) {
        SR_LOG("Scene::PlayScene() : play scene \"{}\"", path);
        StringView extension = path.GetExtensionView();

        /// У каждого процесса своя копия: экземпляры движка запускаются одновременно, а открытый другим процессом
        /// файл Windows заменить не дает
        const String runtimeName = SR_FORMAT("{}-{}", SR_WORLD_NS::Scene::RuntimeScenePath, SR_PLATFORM_NS::GetCurrentProcessId());
        auto&& runtimePath = CoreResLoader::GetCachePath().Concat(runtimeName).ConcatExt(extension);

        if (runtimePath.IsDir()) {
            SR_UTILS_NS::VFS::Instance().Delete(runtimePath);
        }

        SR_LOG("Scene::PlayScene() : copying scene: \n\tFrom: {}\n\tTo: {}", path, runtimePath);

        const bool isDirectory = path.IsDir();
        bool isCopied = false;
        if (isDirectory) {
            isCopied = path.Copy(runtimePath);
        }
        else {
            String data;
            isCopied = FileSystem::ReadFile(path, data) && VFS::Instance().WriteFileAtomic(runtimePath.ToStringView(), data);
        }

        if (!isCopied) {
            SR_ERROR("Scene::PlayScene() : failed to copy scene!\n\tSource: {}\n\tDestination: {}", path, runtimePath);
            return false;
        }

        auto&& pRuntimeScene = SR_WORLD_NS::Scene::LoadScene(runtimePath);

        /// Сцена уже в памяти, а копия на диске не сохраняется (Engine::FlushScene)
        if (!isDirectory) {
            VFS::Instance().Delete(runtimePath.ToStringView());
        }

        if (!pRuntimeScene) {
            return false;
        }

        SceneAllocator::Instance().AddSceneToQueue(pRuntimeScene);
        return true;
    }

    ISceneModule* Scene::GetModule(StringView name) const {
        SR_TRACY_ZONE;
        auto&& pIt = m_modules.find(name);
        return pIt != m_modules.end() ? pIt->second : nullptr;
    }

    void Scene::SetModule(StringView name, ISceneModule *pModule) {
        m_modules[name] = pModule;
    }

    void Scene::RegisterActiveComponent(StringAtom typeName, SR_UTILS_NS::Component* pComponent) {
        if (!pComponent) {
            return;
        }

        auto&& components = m_activeComponents[typeName];
        for (auto&& pRegistered : components) {
            if (pRegistered == pComponent) {
                return;
            }
        }

        components.emplace_back(pComponent);
    }

    void Scene::UnregisterActiveComponent(StringAtom typeName, SR_UTILS_NS::Component* pComponent) {
        auto&& pIt = m_activeComponents.find(typeName);
        if (pIt == m_activeComponents.end()) {
            return;
        }

        auto&& components = pIt->second;
        for (auto pComponentIt = components.begin(); pComponentIt != components.end(); ++pComponentIt) {
            if (*pComponentIt == pComponent) {
                components.erase(pComponentIt);
                return;
            }
        }
    }

    const Vector<SR_UTILS_NS::Component*>& Scene::GetActiveComponents(StringAtom typeName) const noexcept {
        static const Vector<SR_UTILS_NS::Component*> empty;

        auto&& pIt = m_activeComponents.find(typeName);
        return pIt != m_activeComponents.end() ? pIt->second : empty;
    }

    void Scene::ShiftOrigin(const SR_MATH_NS::FVector3& delta) {
        SR_TRACY_ZONE;

        const SR_MATH_NS::FVector3 offset = -delta;

        auto&& shiftObject = [&offset](const SceneObjectPtr& pObject) {
            if (!pObject || pObject->GetParent() || pObject->IsDestroyed()) {
                return;
            }

            auto&& pGameObject = dynamic_cast<const SR_UTILS_NS::GameObject*>(pObject.Get());
            if (!pGameObject) {
                return;
            }

            /// Только 3D: у UI (TransformRect, Transform2D) свои координаты экрана
            auto&& pTransform = pGameObject->TryGetTransform();
            if (pTransform && pTransform->GetMeasurement() == SR_UTILS_NS::Measurement::Space3D) {
                pTransform->GlobalTranslate(offset);
            }
        };

        for (auto&& pObject : GetRootSceneObjects()) {
            shiftObject(pObject);
        }

        /// Созданные в этом кадре объекты ещё не в списке корней, но уже стоят в старых координатах
        for (auto&& pObject : m_newQueue) {
            shiftObject(pObject);
        }

        for (auto&& [name, pModule] : m_modules) {
            if (pModule) {
                pModule->OnOriginShifted(delta);
            }
        }

        for (auto&& pObject : GetRootSceneObjects()) {
            if (pObject && !pObject->IsDestroyed()) {
                NotifyOriginShifted(*pObject, delta);
            }
        }

        /// OnOriginShifted may add new objects to the queue
        for (SizeType i = 0; i < m_newQueue.size(); ++i) {
            const SceneObjectPtr pObject = m_newQueue[i];
            if (pObject && !pObject->GetParent() && !pObject->IsDestroyed()) {
                NotifyOriginShifted(*pObject, delta);
            }
        }
    }

    void Scene::NotifyOriginShifted(SceneObject& object, const SR_MATH_NS::FVector3& delta) {
        for (auto&& pComponent : object.GetComponents()) {
            if (pComponent) {
                pComponent->OnOriginShifted(delta);
            }
        }

        for (auto&& pChild : object.GetChildrenRef()) {
            if (pChild && !pChild->IsDestroyed()) {
                NotifyOriginShifted(*pChild, delta);
            }
        }
    }
}
