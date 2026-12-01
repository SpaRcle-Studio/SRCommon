//
// Created by Monika on 08.01.2022.
//

#ifndef SR_ENGINE_ENTITY_CONTROLLER_H
#define SR_ENGINE_ENTITY_CONTROLLER_H

#include <Utils/ECS/Entity.h>

namespace SR_UTILS_NS {
    typedef SR_HTYPES_NS::Function<Entity::Ptr(void)> EntityAllocator;

    class SR_COMMON_DLL_API EntityController final : public SR_HTYPES_NS::RefObject<EntityController, SR_UTILS_NS::RefOwnership::External> {
        using Super = SR_HTYPES_NS::RefObject<EntityController, SR_UTILS_NS::RefOwnership::External>;
        static std::atomic<EntityController*> ACTIVE_CONTROLLER;
    public:
        using Ptr = SR_HTYPES_NS::Ref<EntityController>;

    public:
        EntityController();
        ~EntityController() override;

    public:
        static EntityController* GetActiveController();

        void SetActiveController();

        EntityId Register(const Entity::Ptr& pEntity, EntityId wantedId = SR_ID_INVALID);

        void Unregister(const EntityId& id);
        bool Reserve(const EntityId& id);
        bool UnReserve(const EntityId& id);
        bool TryUnReserve(const EntityId& id);

        SR_NODISCARD Entity::Ptr GetReserved(const EntityId& id, const EntityAllocator& allocator);
        SR_NODISCARD Entity::Ptr FindById(const EntityId& id) const;

        SR_NODISCARD bool IsIdUsed(const EntityId& id) const;

    private:
        SR_HTYPES_NS::FlatHashMap<EntityId, Entity::Ptr> m_entities;
        SR_HTYPES_NS::FlatHashSet<EntityId> m_reserved;

        EntityId m_nextId = SR_INVALID_ENTITY_ID;

    };

    class SR_COMMON_DLL_API EntityIdList : public SR_UTILS_NS::NonCopyable {
    public:
        using Optional = std::optional<EntityIdList>;

        explicit EntityIdList(EntityController::Ptr pController)
            : m_pController(std::move(pController))
        { }

        ~EntityIdList() override {
            if (m_pController && m_isReserved) {
                UnReserveIds();
            }
        }

        EntityIdList(EntityIdList&& other) noexcept
            : m_entityIds(std::move(other.m_entityIds))
            , m_pController(std::move(other.m_pController))
            , m_isReserved(other.m_isReserved)
        { }

        EntityIdList& operator=(EntityIdList&& other) noexcept {
            if (this != &other) {
                m_entityIds = std::move(other.m_entityIds);
                m_pController = std::move(other.m_pController);
                m_isReserved = other.m_isReserved;
            }
            return *this;
        }

    public:
        SR_NODISCARD bool IsReserved() const { return m_isReserved; }

        void Reserve(const uint64_t size) { m_entityIds.reserve(size); }

        void ReserveIds();
        void UnReserveIds();

        void Clear();

        void Add(EntityId id);
        void Add(const EntityIdList& list);
        void Add(const Vector<EntityId>& list);

    private:
        Vector<EntityId> m_entityIds;
        EntityController::Ptr m_pController;
        bool m_isReserved = false;

    };
}

#endif //SR_ENGINE_ENTITY_CONTROLLER_H
