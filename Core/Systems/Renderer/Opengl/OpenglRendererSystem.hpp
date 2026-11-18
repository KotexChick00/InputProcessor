#pragma once
#include <Systems/Renderer/IRendererSystem.hpp>
#include <Systems/Renderer/Opengl/OpenglRendererCommand.hpp>
#include <Systems/Renderer/Opengl/OpenglResourceManager.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameBufferManager.hpp>
#include <memory>

namespace CoreEngine
{
    class OpenglRendererSystem : public IRendererSystem
    {
    public:
        ~OpenglRendererSystem() override;
        static OpenglRendererSystem* GetInstance();

        static void SFree();

        // ECS::ISystem
        void OnUpdate(float deltaTime) override;

        void Free() override;
        void Config(RendererConfiguration configuration) override;
        BaseRendererCommand* GetRendererCommand() override;
        BaseResourceManager* GetResourceManager() override;
        BaseFrameBufferManager* GetFrameBufferManager() override;

        RendererConfiguration GetConfig() override;

    private:
        OpenglRendererSystem();

        // Applies the render states to GL (shared by Config and the per-mesh MeshConfigComponent).
        static void ApplyRenderStates(const DepthOptions& depthOptions, const StencilOptions& stencilOptions, const BlendOptions& blendOptions, const CullFaceOptions& cullFaceOptions);
        void ApplyDefaultRenderStates();

        // Shader for the meshes without their own: created on first use (the GL context is current by then).
        IShader* GetDefaultMeshShader();

    private:
        RendererConfiguration mConfiguration;
        IShader* mDefaultMeshShader = nullptr; // Owned by the resource manager
        bool mDefaultMeshShaderFailed = false; // Don't retry a shader that didn't compile

        inline static OpenglRendererSystem* sInstance = nullptr;
    };
}
