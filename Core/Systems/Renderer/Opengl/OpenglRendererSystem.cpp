#include <Systems/Renderer/Opengl/OpenglRendererSystem.hpp>
#include <Systems/Renderer/Opengl/OpenglResourceManager.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Opengl/OpenglConstantFactory.hpp>
#include <ECS/ComponentManager.hpp>
#include <Logger/Logger.hpp>
#include <glad/glad.h>

namespace CoreEngine
{
    // Default mesh shader, for the meshes without their own: positions as they are, vertex color (attribute 3, RGBA).
    static const char* DEFAULT_MESH_VERTEX_SHADER = R"(#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 3) in vec4 aColor;
out vec4 vColor;
void main()
{
    vColor = aColor;
    gl_Position = vec4(aPosition, 1.0);
}
)";

    static const char* DEFAULT_MESH_FRAGMENT_SHADER = R"(#version 330 core
in vec4 vColor;
out vec4 FragColor;
void main()
{
    FragColor = vColor;
}
)";

    OpenglRendererSystem* OpenglRendererSystem::GetInstance()
    {
        if (sInstance == nullptr) sInstance = new OpenglRendererSystem();
        return sInstance;
    }

    void OpenglRendererSystem::SFree()
    {
        if (sInstance != nullptr)
        {
            delete sInstance;
            sInstance = nullptr;
        }
    }

    void OpenglRendererSystem::Free()
    {
        OpenglRendererSystem::SFree();
    }

    void OpenglRendererSystem::OnUpdate(float deltaTime)
    {
        ECS::ComponentManager& components = ECS::ComponentManager::GetInstance();
        ECS::ComponentView<MeshComponent> meshes = components.GetEnabledComponents<MeshComponent>();
        if (meshes.Empty())
        {
            return;
        }

        BaseResourceManager* resourceManager = GetResourceManager();
        BaseRendererCommand* rendererCommand = GetRendererCommand();

        // GL holds the renderer's states (Config) until a mesh with a MeshConfigComponent is drawn.
        // appliedConfig null = the renderer's states. States and program are switched only when they change.
        const MeshConfigComponent* appliedConfig = nullptr;
        IShader* boundShader = nullptr;
        for (MeshComponent& mesh : meshes)
        {
            if (mesh.IsDirty())
            {
                mesh.UploadToGPU(resourceManager);
            }
            if (!mesh.IsUploaded())
            {
                continue;
            }

            IShader* shader = mesh.GetShader() != nullptr ? mesh.GetShader() : GetDefaultMeshShader();
            if (shader == nullptr)
            {
                continue;
            }
            if (shader != boundShader)
            {
                shader->Use();
                boundShader = shader;
            }

            // No (or a disabled) MeshConfigComponent: the renderer's states.
            const MeshConfigComponent* config = components.GetComponentByEntityID<MeshConfigComponent>(mesh.GetOwner());
            if (config != nullptr && !config->IsEnabled())
            {
                config = nullptr;
            }
            if (config != appliedConfig)
            {
                if (config != nullptr)
                {
                    ApplyRenderStates(config->DepthOptions, config->StencilOptions, config->BlendOptions, config->CullFaceOptions);
                }
                else
                {
                    ApplyDefaultRenderStates();
                }
                appliedConfig = config;
            }

            mesh.GetVertexBuffer()->Bind();
            mesh.GetIndexBuffer()->Bind();
            rendererCommand->DrawIndex(RenderMode::Triangles, static_cast<unsigned int>(mesh.GetIndexCount()));
            mesh.GetIndexBuffer()->UnBind();
            mesh.GetVertexBuffer()->UnBind();
        }
        if (boundShader != nullptr)
        {
            boundShader->Unuse();
        }
        if (appliedConfig != nullptr)
        {
            ApplyDefaultRenderStates(); // Restore the renderer's states for whatever is drawn next
        }
    }

    IShader* OpenglRendererSystem::GetDefaultMeshShader()
    {
        if (mDefaultMeshShader == nullptr && !mDefaultMeshShaderFailed)
        {
            mDefaultMeshShader = GetResourceManager()->CreateShaderFromSources(DEFAULT_MESH_VERTEX_SHADER, DEFAULT_MESH_FRAGMENT_SHADER);
            if (mDefaultMeshShader == nullptr)
            {
                mDefaultMeshShaderFailed = true;
                IP_ENGINE_ERROR("OpenglRendererSystem: failed to compile the default mesh shader, meshes won't be drawn");
            }
        }
        return mDefaultMeshShader;
    }

    OpenglRendererSystem::OpenglRendererSystem()
    {
    }

    OpenglRendererSystem::~OpenglRendererSystem()
    {
        OpenglRendererCommand::Free();
        OpenglResourceManager::Free();
        OpenglFrameBufferManager::Free();
        sInstance = nullptr;
    }

    void OpenglRendererSystem::Config(RendererConfiguration configuration)
    {
        mConfiguration = configuration;

        // Clear color
        glClearColor(
            mConfiguration.ClearBufferColor.Red,
            mConfiguration.ClearBufferColor.Green,
            mConfiguration.ClearBufferColor.Blue,
            mConfiguration.ClearBufferColor.Alpha);

        // Viewport
        glViewport(
            mConfiguration.ViewPortOptions.X,
            mConfiguration.ViewPortOptions.Y,
            mConfiguration.ViewPortOptions.Width,
            mConfiguration.ViewPortOptions.Height);

        ApplyDefaultRenderStates();

        IP_ENGINE_TRACE("OpenglRendererSystem configured");
    }

    void OpenglRendererSystem::ApplyDefaultRenderStates()
    {
        ApplyRenderStates(mConfiguration.DepthOptions, mConfiguration.StencilOptions, mConfiguration.BlendOptions, mConfiguration.CullFaceOptions);
    }

    void OpenglRendererSystem::ApplyRenderStates(const DepthOptions& depthOptions, const StencilOptions& stencilOptions, const BlendOptions& blendOptions, const CullFaceOptions& cullFaceOptions)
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

    BaseRendererCommand* OpenglRendererSystem::GetRendererCommand()
    {
        return OpenglRendererCommand::GetInstance();
    }

    BaseResourceManager* OpenglRendererSystem::GetResourceManager()
    {
        return OpenglResourceManager::GetInstance();
    }

    BaseFrameBufferManager* OpenglRendererSystem::GetFrameBufferManager()
    {
        return OpenglFrameBufferManager::GetInstance();
    }

    RendererConfiguration OpenglRendererSystem::GetConfig()
    {
        return mConfiguration;
    }
}
