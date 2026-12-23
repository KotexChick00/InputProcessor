#pragma once
#include <pch.h>
#include <ECS/ECSType.hpp>
#include <ECS/ComponentManager.hpp>
#include <ECS/EntityManager.hpp>

namespace CoreEngine
{
    namespace ECS
    {
        // Facade over an entity: a lightweight handle (the EntityID and its generation) that forwards to the ECS
        // managers. Copies refer to the same entity. Create it with ECS::CreateActor(). It can be kept for later: once
        // its entity is destroyed it is invalid for good, also when a newer entity gets the id. An invalid actor has no
        // components.
        class CORE_API Actor
        {
        public:
            Actor() = default;
            // The entity that has this id now.
            explicit Actor(EntityID entityID);

            template <typename T, typename... Args>
            T* AddComponent(Args&&... args)
            {
                CORE_ASSERT(IsValid() && "Can't add a component to a destroyed actor!");
                return ComponentManager::GetInstance().AddComponent<T>(mEntityID, std::forward<Args>(args)...);
            }

            template <typename T>
            T* GetComponent() const
            {
                return IsValid() ? ComponentManager::GetInstance().GetComponentByEntityID<T>(mEntityID) : nullptr;
            }

            template <typename T>
            bool HasComponent() const
            {
                return IsValid() && ComponentManager::GetInstance().HasComponent<T>(mEntityID);
            }

            template <typename T>
            void RemoveComponent()
            {
                if (IsValid())
                {
                    ComponentManager::GetInstance().RemoveComponent<T>(mEntityID);
                }
            }

            // A disabled component stays attached but is skipped by ComponentManager::GetEnabledComponents<T>().
            template <typename T>
            void SetComponentEnabled(bool enabled)
            {
                if (IsValid())
                {
                    ComponentManager::GetInstance().SetComponentEnabled<T>(mEntityID, enabled);
                }
            }

            template <typename T>
            void EnableComponent()
            {
                SetComponentEnabled<T>(true);
            }

            template <typename T>
            void DisableComponent()
            {
                SetComponentEnabled<T>(false);
            }

            // False when the actor has no component of type T.
            template <typename T>
            bool IsComponentEnabled() const
            {
                return IsValid() && ComponentManager::GetInstance().IsComponentEnabled<T>(mEntityID);
            }

            // Removes every component and recycles the id. Other copies of this actor become invalid.
            void Destroy();

            CORE_FORCE_INLINE EntityID GetID() const { return mEntityID; }
            // Tells this entity from the ones that had or will have the same id (EntityManager::GetGeneration).
            CORE_FORCE_INLINE uint32_t GetGeneration() const { return mGeneration; }
            // The entity this actor was made for is alive.
            bool IsValid() const;

            bool operator==(const Actor& other) const = default;

        private:
            EntityID mEntityID = INVALID_ENTITY_ID;
            uint32_t mGeneration = 0;
        };
    }
}
