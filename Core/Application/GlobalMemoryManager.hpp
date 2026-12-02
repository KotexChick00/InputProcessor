#pragma once
#include <pch.h>
#include <Memory/MemoryManager.hpp>

namespace CoreEngine
{
    struct CORE_API GlobalMemoryConfiguration
    {
        // Sizes of the allocators owned by the engine-wide MemoryManager.
        MemoryConfiguration MemoryManagerConfig = {1024 * 1024, 1024 * 1024};
    };

    // Engine-wide memory singleton. The Application calls Init in its Init, Update at the start of
    // every frame (resets per-frame memory) and Shutdown in its Shutdown (reports stack leaks).
    class CORE_API GlobalMemoryManager
    {
    public:
        GlobalMemoryManager(const GlobalMemoryManager&) = delete;
        GlobalMemoryManager& operator=(const GlobalMemoryManager&) = delete;

        // FOR CORE
        void Init(const GlobalMemoryConfiguration& config);
        void Shutdown();
        void Update();

        // FOR CLIENT
        void Clear();
        CORE_FORCE_INLINE bool IsInitialized() const { return mMemoryManager != nullptr; }
        CORE_FORCE_INLINE MemoryManager* GetMemoryManager() const { return mMemoryManager.get(); }
        CORE_FORCE_INLINE const GlobalMemoryConfiguration& GetConfig() const { return mConfig; }

        static GlobalMemoryManager* GetInstance()
        {
            static GlobalMemoryManager globalMemoryManager;
            return &globalMemoryManager;
        }

    private:
        GlobalMemoryManager() = default;
        ~GlobalMemoryManager() = default;

    private:
        GlobalMemoryConfiguration mConfig;
        Unique<MemoryManager> mMemoryManager = nullptr;
    };
}
