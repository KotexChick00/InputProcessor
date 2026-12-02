#pragma once
#include <pch.h>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <Systems/Renderer/BaseRendererCommand.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>
#include <Systems/Renderer/Resource/BaseFrameBufferManager.hpp>
#include <Systems/Renderer/Shadow/ISoftShadowStrategy.hpp>

namespace CoreEngine
{
    // Built-in shaders of the RendererSystem; each platform provides their sources in its shading language.
    enum class DefaultShaderType
    {
        VertexColor,     // Meshes without a MeshMaterialComponent
        Phong,           // MeshMaterialComponents without a shader (uniforms in Material/PhongShaderUniforms.hpp)
        Skybox,          // The scene's SkyboxComponent (samplerCube SHADER_UNIFORM_SKYBOX)
        ShadowDepth,     // Depth pass of a directional/spot shadow map (uLightSpace)
        PointShadowDepth // Depth pass of a point shadow cubemap face (distance to uLightPosition / uFarPlane)
    };

    struct CORE_API ShaderSources
    {
        const char* Vertex = nullptr;
        const char* Fragment = nullptr;
    };

    // Graphics API side of the renderer: everything the RendererSystem needs that depends on the API
    // (Opengl, DirectX, Vulkan). Created by RendererPlatformFactory and owned by the Application (the RendererSystem borrows it); GPU
    // resources must be released while its context is still current.
    class CORE_API IRendererPlatform
    {
    public:
        virtual ~IRendererPlatform() = default;

        virtual BaseRendererCommand* GetRendererCommand() = 0;
        virtual BaseResourceManager* GetResourceManager() = 0;
        virtual BaseFrameBufferManager* GetFrameBufferManager() = 0;

        // Applies the whole configuration: clear color, viewport and render states.
        virtual void ApplyConfiguration(const RendererConfiguration& configuration) = 0;
        // Applies the render states only (used per mesh by a MeshConfigComponent).
        virtual void ApplyRenderStates(const DepthOptions& depthOptions, const StencilOptions& stencilOptions, const BlendOptions& blendOptions, const CullFaceOptions& cullFaceOptions) = 0;

        // Sources of a built-in shader, valid for the platform's lifetime.
        virtual ShaderSources GetDefaultShaderSources(DefaultShaderType type) const = 0;
        // The shadow filtering of the spec, written for the platform's built-in lit shader. Null when unsupported.
        virtual Unique<ISoftShadowStrategy> CreateSoftShadowStrategy(SoftShadowSpec spec) const = 0;
    };
}
