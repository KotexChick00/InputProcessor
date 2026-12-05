#pragma once
#include <Systems/Renderer/IRendererPlatform.hpp>

namespace CoreEngine
{
    // Opengl side of the renderer: the Opengl command/resource/framebuffer managers, the GL render states
    // and the GLSL sources of the built-in shaders (OpenglDefaultShaders.hpp).
    // The managers are singletons released by the destructor, so keep a single platform alive at a time.
    class OpenglRendererPlatform : public IRendererPlatform
    {
    public:
        OpenglRendererPlatform() = default;
        ~OpenglRendererPlatform() override;

        OpenglRendererPlatform(const OpenglRendererPlatform&) = delete;
        OpenglRendererPlatform& operator=(const OpenglRendererPlatform&) = delete;

        BaseRendererCommand* GetRendererCommand() override;
        BaseResourceManager* GetResourceManager() override;
        BaseFrameBufferManager* GetFrameBufferManager() override;

        void ApplyConfiguration(const RendererConfiguration& configuration) override;
        void ApplyRenderStates(const DepthOptions& depthOptions, const StencilOptions& stencilOptions, const BlendOptions& blendOptions, const CullFaceOptions& cullFaceOptions) override;

        ShaderSources GetDefaultShaderSources(DefaultShaderType type) const override;
        Unique<ISoftShadowStrategy> CreateSoftShadowStrategy(SoftShadowSpec spec) const override;
    };
}
