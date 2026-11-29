#include <ECS/ECS.hpp>
#include <ECS/SystemManager.hpp>

namespace CoreEngine
{
    namespace ECS
    {
        Actor CreateActor()
        {
            return Actor(EntityManager::GetInstance().Create());
        }

        void DestroyActor(Actor& actor)
        {
            actor.Destroy();
        }

        Actor GetActor(EntityID entityID)
        {
            return EntityManager::GetInstance().IsAlive(entityID) ? Actor(entityID) : Actor();
        }

        void Shutdown()
        {
            // Systems may still read components in OnDestroy, so they go first.
            SystemManager::GetInstance().Shutdown();
            ComponentManager::GetInstance().Clear();
            EntityManager::GetInstance().Clear();
        }
    }
}
