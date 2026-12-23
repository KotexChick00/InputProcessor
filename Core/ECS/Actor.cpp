#include <ECS/Actor.hpp>
#include <Logger/Logger.hpp>

namespace CoreEngine
{
    namespace ECS
    {
        Actor::Actor(EntityID entityID)
            : mEntityID(entityID)
            , mGeneration(EntityManager::GetInstance().GetGeneration(entityID))
        { }

        void Actor::Destroy()
        {
            if (!IsValid())
            {
                IP_ENGINE_WARN("Can't destroy actor {} because it isn't alive!", mEntityID);
                return;
            }

            ComponentManager::GetInstance().RemoveAllComponents(mEntityID);
            EntityManager::GetInstance().Destroy(mEntityID);
            *this = Actor();
        }

        bool Actor::IsValid() const
        {
            const EntityManager& entities = EntityManager::GetInstance();
            return entities.IsAlive(mEntityID) && entities.GetGeneration(mEntityID) == mGeneration;
        }
    }
}
