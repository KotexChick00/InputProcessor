#pragma once
#include <pch.h>
#include <ECS/ECSType.hpp>

namespace CoreEngine
{
    namespace ECS
    {
        // Hands out entity ids and recycles the ids of destroyed entities.
        class CORE_API EntityManager
        {
        public:
            static EntityManager& GetInstance();

            EntityManager(const EntityManager&) = delete;
            EntityManager& operator=(const EntityManager&) = delete;

            // Reuses the oldest destroyed id first, otherwise makes a new one.
            EntityID Create();
            void Destroy(EntityID entityID);
            bool IsAlive(EntityID entityID) const;
            // How often the id was given back. An id is reused, but never with the same generation, not even after
            // Clear(): whoever keeps an id for later keeps this too and compares it, to tell the entity from a newer
            // one. An Actor does.
            uint32_t GetGeneration(EntityID entityID) const;

            CORE_FORCE_INLINE size_t GetAliveCount() const { return mAliveCount; }

            // Forgets every entity; ids start from 0 again.
            void Clear();

        private:
            EntityManager() = default;
            ~EntityManager() = default;

        private:
            std::vector<bool> mAlive;           // Indexed by EntityID
            std::vector<uint32_t> mGenerations; // Indexed by EntityID
            std::queue<EntityID> mRecycledIDs;  // FIFO so a freed id isn't handed out again right away
            uint32_t mFirstGeneration = 0;      // Of a new id: above every generation given out before Clear()
            EntityID mNextID = 0;
            size_t mAliveCount = 0;
        };
    }
}
