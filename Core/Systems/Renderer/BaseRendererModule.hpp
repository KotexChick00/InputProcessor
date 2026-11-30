#pragma once
#include <pch.h>
#include <Application/GlobalMemoryManager.hpp>

namespace CoreEngine
{
    // Base of the parts a renderer is made of (BaseRendererCommand, BaseResourceManager,
    // BaseFrameBufferManager). It holds the engine-wide GlobalMemoryManager: derived classes
    // must reach it through GetGlobalMemoryManager().
    class CORE_API BaseRendererModule
    {
    public:
        BaseRendererModule()
            : mGlobalMemoryManager(GlobalMemoryManager::GetInstance())
        {
        }
        virtual ~BaseRendererModule() = default;

        BaseRendererModule(const BaseRendererModule&) = delete;
        BaseRendererModule& operator=(const BaseRendererModule&) = delete;

    protected:
        CORE_FORCE_INLINE GlobalMemoryManager* GetGlobalMemoryManager() const { return mGlobalMemoryManager; }

    private:
        GlobalMemoryManager* mGlobalMemoryManager = nullptr; // Borrowed, engine singleton
    };
}
