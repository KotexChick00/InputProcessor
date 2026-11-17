#pragma once
#include <Systems/Renderer/IRenderer.hpp>
#include <Systems/Renderer/Opengl/OpenglRendererCommand.hpp>
#include <Systems/Renderer/Opengl/OpenglResourceManager.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameBufferManager.hpp>
#include <memory>

namespace CoreEngine
{
    class OpenglRenderer : public IRenderer
    {
    public:
        ~OpenglRenderer() override;
        static OpenglRenderer* GetInstance();

        static void SFree();

        void Free() override;
        void Config(RendererConfiguration configuration) override;
        IRendererCommand* GetRendererCommand() override;
        IResourceManager* GetResourceManager() override;
        IFrameBufferManager* GetFrameBufferManager() override;

        RendererConfiguration GetConfig() override;

    private:
        OpenglRenderer();

        RendererConfiguration mConfiguration;

        inline static OpenglRenderer* sInstance = nullptr;
    };
}
