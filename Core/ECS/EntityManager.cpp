#include <ECS/EntityManager.hpp>
#include <Logger/Logger.hpp>
#include <algorithm>

namespace CoreEngine
{
    namespace ECS
    {
        EntityManager& EntityManager::GetInstance()
        {
            static EntityManager sInstance;
            return sInstance;
        }

        EntityID EntityManager::Create()
        {
            EntityID entityID = INVALID_ENTITY_ID;
            if (!mRecycledIDs.empty())
            {
                entityID = mRecycledIDs.front();
                mRecycledIDs.pop();
            }
            else
            {
                CORE_ASSERT(mNextID != INVALID_ENTITY_ID && "Out of entity ids!");
                entityID = mNextID++;
                mAlive.push_back(false);
                mGenerations.push_back(mFirstGeneration);
            }

            mAlive[entityID] = true;
            ++mAliveCount;
            return entityID;
        }

        void EntityManager::Destroy(EntityID entityID)
        {
            if (!IsAlive(entityID))
            {
                IP_ENGINE_WARN("Can't destroy entity {} because it isn't alive!", entityID);
                return;
            }

            mAlive[entityID] = false;
            ++mGenerations[entityID];
            mRecycledIDs.push(entityID);
            --mAliveCount;
        }

        bool EntityManager::IsAlive(EntityID entityID) const
        {
            return entityID < mAlive.size() && mAlive[entityID];
        }

        uint32_t EntityManager::GetGeneration(EntityID entityID) const
        {
            return entityID < mGenerations.size() ? mGenerations[entityID] : 0;
        }

        void EntityManager::Clear()
        {
            if (!mGenerations.empty())
            {
                mFirstGeneration = *std::ranges::max_element(mGenerations) + 1;
            }
            mAlive.clear();
            mGenerations.clear();
            mRecycledIDs = {};
            mNextID = 0;
            mAliveCount = 0;
        }
    }
}
