#include <Systems/Renderer/Opengl/OpenglRendererPlatform.hpp>
#include <Systems/Renderer/Opengl/OpenglRendererCommand.hpp>
#include <Systems/Renderer/Opengl/OpenglResourceManager.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameBufferManager.hpp>
#include <Systems/Renderer/Opengl/OpenglConstantFactory.hpp>
#include <Systems/Renderer/Opengl/OpenglDefaultShaders.hpp>
#include <Systems/Renderer/Skinning/Skin.hpp>
#include <Systems/Renderer/LightData.hpp>
#include <Systems/Renderer/Shadow/Opengl/OpenglHardShadowStrategy.hpp>
#include <Systems/Renderer/Shadow/Opengl/OpenglPcfShadowStrategy.hpp>
#include <glad/glad.h>
#include <format>
#include <string>

namespace CoreEngine
{
    OpenglRendererPlatform::~OpenglRendererPlatform()
    {
        OpenglRendererCommand::Free();
        OpenglResourceManager::Free();
        OpenglFrameBufferManager::Free();
    }

    BaseRendererCommand* OpenglRendererPlatform::GetRendererCommand()
    {
        return OpenglRendererCommand::GetInstance();
    }

    BaseResourceManager* OpenglRendererPlatform::GetResourceManager()
    {
        return OpenglResourceManager::GetInstance();
    }

    BaseFrameBufferManager* OpenglRendererPlatform::GetFrameBufferManager()
    {
        return OpenglFrameBufferManager::GetInstance();
    }

    void OpenglRendererPlatform::ApplyConfiguration(const RendererConfiguration& configuration)
    {
        // Clear color
        glClearColor(
            configuration.ClearBufferColor.Red,
            configuration.ClearBufferColor.Green,
            configuration.ClearBufferColor.Blue,
            configuration.ClearBufferColor.Alpha);

        // Viewport
        glViewport(
            configuration.ViewPortOptions.X,
            configuration.ViewPortOptions.Y,
            configuration.ViewPortOptions.Width,
            configuration.ViewPortOptions.Height);

        // Filters a cubemap across the edges of its faces: without it a skybox shows a line along them.
        glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);

        ApplyRenderStates(configuration.DepthOptions, configuration.StencilOptions, configuration.BlendOptions, configuration.CullFaceOptions);
    }

    void OpenglRendererPlatform::ApplyRenderStates(const DepthOptions& depthOptions, const StencilOptions& stencilOptions, const BlendOptions& blendOptions, const CullFaceOptions& cullFaceOptions)
    {
        // Depth
        if (depthOptions.Enabled)
        {
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(OpenglConstantFactory::ToGLEnum(depthOptions.PassFunc));
            glDepthMask(depthOptions.Operation == DepthOperation::ReadOnly ? GL_FALSE : GL_TRUE);
        }
        else
        {
            glDisable(GL_DEPTH_TEST);
        }

        // Stencil
        if (stencilOptions.Enabled)
        {
            glEnable(GL_STENCIL_TEST);
            glStencilFunc(OpenglConstantFactory::ToGLEnum(stencilOptions.PassFunc), stencilOptions.ReferenceValue, static_cast<GLuint>(stencilOptions.MaskValue));
            glStencilOp(
                OpenglConstantFactory::ToGLEnum(stencilOptions.OnStencilPassFail),
                OpenglConstantFactory::ToGLEnum(stencilOptions.OnStencilPassDepthFail),
                OpenglConstantFactory::ToGLEnum(stencilOptions.OnStencilPassDepthPass));
        }
        else
        {
            glDisable(GL_STENCIL_TEST);
        }

        // Blending
        if (blendOptions.Enabled)
        {
            glEnable(GL_BLEND);
            glBlendEquation(OpenglConstantFactory::ToGLEnum(blendOptions.BlendEquation));
            glBlendFuncSeparate(
                OpenglConstantFactory::ToGLEnum(blendOptions.SourceFactorRGBFunc),
                OpenglConstantFactory::ToGLEnum(blendOptions.DestinationFactorRGBFunc),
                OpenglConstantFactory::ToGLEnum(blendOptions.SourceAlphaFactorFunc),
                OpenglConstantFactory::ToGLEnum(blendOptions.DestinationAlphaFactorFunc));
        }
        else
        {
            glDisable(GL_BLEND);
        }

        // Cull face
        if (cullFaceOptions.Enabled)
        {
            glEnable(GL_CULL_FACE);
            glCullFace(OpenglConstantFactory::ToGLEnum(cullFaceOptions.CullFaceMode));
            glFrontFace(OpenglConstantFactory::ToGLEnum(cullFaceOptions.CullFaceDirection));
        }
        else
        {
            glDisable(GL_CULL_FACE);
        }
    }

    // The fragment shader of a lit material, put together from the parts of OpenglDefaultShaders.hpp.
    static std::string BuildLitFragmentShader(const char* material, const char* main)
    {
        // #version must be the first line, so the array sizes of the LightBlock can only come after it.
        const std::string header = std::format(
            "#version 410 core\n"
            "#define MAX_DIRECTIONAL_LIGHTS {}\n"
            "#define MAX_POINT_LIGHTS {}\n"
            "#define MAX_SPOT_LIGHTS {}\n"
            "#define MAX_SHADOW_MAPS {}\n",
            MAX_DIRECTIONAL_LIGHTS,
            MAX_POINT_LIGHTS,
            MAX_SPOT_LIGHTS,
            MAX_SHADOW_MAPS
        );
        return header + LIT_FRAGMENT_INPUTS + material + LIT_FRAGMENT_LIGHTING + main;
    }

    // A vertex shader that can skin its mesh: the #version and the size of the JointBlock go before the shared part.
    static std::string BuildVertexShader(const char* version, const char* body)
    {
        return std::format("#version {} core\n#define MAX_SKIN_JOINTS {}\n", version, MAX_SKIN_JOINTS) +
            SKINNING_VERTEX_INPUTS + body;
    }

    ShaderSources OpenglRendererPlatform::GetDefaultShaderSources(DefaultShaderType type) const
    {
        static const std::string VERTEX_COLOR_VERTEX_SHADER =
            BuildVertexShader("330", DEFAULT_VERTEX_COLOR_VERTEX_SHADER);
        static const std::string LIT_SHADER = BuildVertexShader("410", LIT_VERTEX_SHADER);
        static const std::string SHADOW_DEPTH_VERTEX_SHADER =
            BuildVertexShader("330", DEFAULT_SHADOW_DEPTH_VERTEX_SHADER);
        static const std::string POINT_SHADOW_DEPTH_VERTEX_SHADER =
            BuildVertexShader("330", DEFAULT_POINT_SHADOW_DEPTH_VERTEX_SHADER);
        static const std::string PHONG_FRAGMENT_SHADER =
            BuildLitFragmentShader(PHONG_FRAGMENT_MATERIAL, PHONG_FRAGMENT_MAIN);
        static const std::string PBR_FRAGMENT_SHADER = BuildLitFragmentShader(PBR_FRAGMENT_MATERIAL, PBR_FRAGMENT_MAIN);
        switch (type)
        {
        case DefaultShaderType::VertexColor:
            return {VERTEX_COLOR_VERTEX_SHADER.c_str(), DEFAULT_VERTEX_COLOR_FRAGMENT_SHADER};
        case DefaultShaderType::Phong:            return {LIT_SHADER.c_str(), PHONG_FRAGMENT_SHADER.c_str()};
        case DefaultShaderType::Pbr:              return {LIT_SHADER.c_str(), PBR_FRAGMENT_SHADER.c_str()};
        case DefaultShaderType::Skybox:           return {DEFAULT_SKYBOX_VERTEX_SHADER, DEFAULT_SKYBOX_FRAGMENT_SHADER};
        case DefaultShaderType::ShadowDepth:
            return {SHADOW_DEPTH_VERTEX_SHADER.c_str(), DEFAULT_SHADOW_DEPTH_FRAGMENT_SHADER};
        case DefaultShaderType::PointShadowDepth:
            return {POINT_SHADOW_DEPTH_VERTEX_SHADER.c_str(), DEFAULT_POINT_SHADOW_DEPTH_FRAGMENT_SHADER};
        default:                                  return {};
        }
    }

    Unique<ISoftShadowStrategy> OpenglRendererPlatform::CreateSoftShadowStrategy(SoftShadowSpec spec) const
    {
        switch (spec)
        {
        case SoftShadowSpec::Hard: return std::make_unique<OpenglHardShadowStrategy>();
        case SoftShadowSpec::PCF:  return std::make_unique<OpenglPcfShadowStrategy>();
        default:                   return nullptr;
        }
    }
}
