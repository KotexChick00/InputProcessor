#include <Application/GlobalMemoryManager.hpp>
#include <Logger/Logger.hpp>

namespace CoreEngine
{
    void GlobalMemoryManager::Init(const GlobalMemoryConfiguration& config)
    {
        if (mMemoryManager)
        {
            IP_ENGINE_WARN("GlobalMemoryManager is already initialized, it will be re-initialized!");
        }

        mConfig = config;
        mMemoryManager.reset(); // Destroy the old manager first so both are never alive at once.
        mMemoryManager = std::make_unique<MemoryManager>(mConfig.MemoryManagerConfig);
    }

    void GlobalMemoryManager::Shutdown()
    {
        mMemoryManager.reset();
    }

    void GlobalMemoryManager::Update()
    {
        if (mMemoryManager)
        {
            mMemoryManager->Update();
        }
    }

    void GlobalMemoryManager::Clear()
    {
        if (mMemoryManager)
        {
            mMemoryManager->Clear();
        }
    }
}
