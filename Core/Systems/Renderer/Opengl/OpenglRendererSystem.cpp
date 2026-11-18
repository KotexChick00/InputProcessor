#include <Systems/Renderer/Opengl/OpenglRendererSystem.hpp>
#include <Systems/Renderer/Opengl/OpenglResourceManager.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Opengl/OpenglConstantFactory.hpp>
#include <Systems/Renderer/Opengl/OpenglDefaultShaders.hpp>
#include <Systems/Renderer/ShaderUniforms.hpp>
#include <Systems/Renderer/CameraManager.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <ECS/ComponentManager.hpp>
#include <Logger/Logger.hpp>
#include <glad/glad.h>

namespace CoreEngine
{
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
        if (meshes.Empty() || !CreateDefaultShaders())
        {
            return;
        }

        // GL holds the renderer's states (Config) between draws: a MeshConfigComponent only affects the draw
        // of its own mesh (DrawMesh restores the renderer's states right after it).

        DrawState state;
        // No material in the scene: skip the per-mesh MeshMaterialComponent lookup.
        state.HasMaterials = !components.GetEnabledComponents<MeshMaterialComponent>().Empty();
        // The main camera, with its aspect ratio following the viewport unless it opted out.
        state.Camera = CameraManager::GetInstance().GetMainCamera();
        if (state.Camera != nullptr && state.Camera->IsAspectRatioFromViewport())
        {
            state.Camera->SetViewportSize(mConfiguration.ViewPortOptions.Width, mConfiguration.ViewPortOptions.Height);
        }
        mCameraAppliedShaders.clear();

        for (MeshComponent& mesh : meshes)
        {
            DrawMesh(mesh, state);
        }

        if (state.BoundShader != nullptr)
        {
            state.BoundShader->Unuse();
        }
    }

    void OpenglRendererSystem::DrawMesh(MeshComponent& mesh, DrawState& state)
    {
        if (mesh.IsDirty())
        {
            mesh.UploadToGPU(GetResourceManager());
        }
        if (!mesh.IsUploaded())
        {
            return;
        }

        ECS::ComponentManager& components = ECS::ComponentManager::GetInstance();

        // No (or a disabled) MeshMaterialComponent: the vertex color shader, no material.
        // Otherwise its shader (the shared Phong shader when it has none) with its MaterialData.
        const MeshMaterialComponent* material = state.HasMaterials ? components.GetComponentByEntityID<MeshMaterialComponent>(mesh.GetOwner()) : nullptr;
        if (material != nullptr && !material->IsEnabled())
        {
            material = nullptr;
        }

        IShader* shader = mVertexColorShader;
        if (material != nullptr)
        {
            shader = material->GetShader() != nullptr ? material->GetShader() : mPhongShader;
        }
        BindShader(shader, state);
        // Every mesh may have its own material, even with the same shader
        if (material != nullptr && material->GetMaterialData() != nullptr)
        {
            material->GetMaterialData()->ApplyMaterial(shader);
        }

        // No (or a disabled) MeshConfigComponent: the renderer's states.
        const MeshConfigComponent* config = components.GetComponentByEntityID<MeshConfigComponent>(mesh.GetOwner());
        if (config != nullptr && !config->IsEnabled())
        {
            config = nullptr;
        }
        if (config != nullptr)
        {
            ApplyRenderStates(config->DepthOptions, config->StencilOptions, config->BlendOptions, config->CullFaceOptions);
        }

        mesh.GetVertexBuffer()->Bind();
        mesh.GetIndexBuffer()->Bind();
        GetRendererCommand()->DrawIndex(RenderMode::Triangles, static_cast<unsigned int>(mesh.GetIndexCount()));
        mesh.GetIndexBuffer()->UnBind();
        mesh.GetVertexBuffer()->UnBind();

        if (config != nullptr)
        {
            ApplyDefaultRenderStates(); // Only this draw uses the mesh's states
        }
    }

    void OpenglRendererSystem::BindShader(IShader* shader, DrawState& state)
    {
        if (shader == state.BoundShader)
        {
            return;
        }

        shader->Use();
        state.BoundShader = shader;

        // A program keeps its uniforms: the camera is set once per frame per shader.
        if (std::find(mCameraAppliedShaders.begin(), mCameraAppliedShaders.end(), shader) == mCameraAppliedShaders.end())
        {
            ApplyCamera(shader, state.Camera);
            mCameraAppliedShaders.push_back(shader);
        }
    }

    void OpenglRendererSystem::ApplyCamera(IShader* shader, const CameraComponent* camera)
    {
        // Without a camera: identity, as if the positions were already in clip space.
        static const glm::mat4 IDENTITY = glm::mat4(1.f);
        const glm::mat4& view = camera != nullptr ? camera->GetViewMatrix() : IDENTITY;
        const glm::mat4& projection = camera != nullptr ? camera->GetProjectionMatrix() : IDENTITY;
        const glm::vec3 viewPosition = camera != nullptr ? camera->GetPosition() : glm::vec3(0.f, 0.f, 1.f);

        // Only the uniforms the shader declares, so a custom shader without them doesn't log every frame.
        if (shader->HasUniform(SHADER_UNIFORM_MODEL))
        {
            shader->SetUniformMatrix4fv(SHADER_UNIFORM_MODEL, glm::value_ptr(IDENTITY)); // Until meshes get a transform
        }
        if (shader->HasUniform(SHADER_UNIFORM_VIEW))
        {
            shader->SetUniformMatrix4fv(SHADER_UNIFORM_VIEW, glm::value_ptr(view));
        }
        if (shader->HasUniform(SHADER_UNIFORM_PROJECTION))
        {
            shader->SetUniformMatrix4fv(SHADER_UNIFORM_PROJECTION, glm::value_ptr(projection));
        }
        if (shader->HasUniform(SHADER_UNIFORM_VIEW_POSITION))
        {
            shader->SetUniform3f(SHADER_UNIFORM_VIEW_POSITION, viewPosition.x, viewPosition.y, viewPosition.z);
        }
    }

    bool OpenglRendererSystem::CreateDefaultShaders()
    {
        if (mDefaultShadersCreated)
        {
            return mVertexColorShader != nullptr && mPhongShader != nullptr;
        }

        mDefaultShadersCreated = true; // Don't retry shaders that didn't compile
        BaseResourceManager* resourceManager = GetResourceManager();
        mVertexColorShader = resourceManager->CreateShaderFromSources(DEFAULT_VERTEX_COLOR_VERTEX_SHADER, DEFAULT_VERTEX_COLOR_FRAGMENT_SHADER);
        mPhongShader = resourceManager->CreateShaderFromSources(DEFAULT_PHONG_VERTEX_SHADER, DEFAULT_PHONG_FRAGMENT_SHADER);
        if (mVertexColorShader == nullptr || mPhongShader == nullptr)
        {
            IP_ENGINE_ERROR("OpenglRendererSystem: failed to compile the default shaders, meshes won't be drawn");
            return false;
        }
        return true;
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
