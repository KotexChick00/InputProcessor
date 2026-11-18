#include <Systems/Renderer/RendererSystem.hpp>
#include <Systems/Renderer/CameraManager.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Renderer/ShaderUniforms.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <ECS/ComponentManager.hpp>
#include <Logger/Logger.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace CoreEngine
{
    RendererSystem::RendererSystem(Unique<IRendererPlatform> platform)
        : ISystem(ECS::ESystemPriority::Low)
        , mPlatform(std::move(platform))
    {
        CORE_ASSERT(mPlatform != nullptr && "The RendererSystem needs a platform!");
    }

    void RendererSystem::Config(RendererConfiguration configuration)
    {
        mConfiguration = configuration;
        mPlatform->ApplyConfiguration(mConfiguration);
        IP_ENGINE_TRACE("RendererSystem configured");
    }

    void RendererSystem::OnUpdate(float deltaTime)
    {
        ECS::ComponentManager& components = ECS::ComponentManager::GetInstance();
        ECS::ComponentView<MeshComponent> meshes = components.GetEnabledComponents<MeshComponent>();
        if (meshes.Empty() || !CreateDefaultResources())
        {
            return;
        }

        // The platform holds the renderer's states (Config) between draws: a MeshConfigComponent only affects
        // the draw of its own mesh (DrawMesh restores the renderer's states right after it).

        DrawState state;
        // No material in the scene: skip the per-mesh MeshMaterialComponent lookup.
        state.HasMaterials = !components.GetEnabledComponents<MeshMaterialComponent>().Empty();
        // The main camera, with its aspect ratio following the viewport unless it opted out.
        state.Camera = CameraManager::GetInstance().GetMainCamera();
        if (state.Camera != nullptr && state.Camera->IsAspectRatioFromViewport())
        {
            state.Camera->SetViewportSize(mConfiguration.ViewPortOptions.Width, mConfiguration.ViewPortOptions.Height);
        }
        UploadLights();
        mFrameUniformShaders.clear();

        for (MeshComponent& mesh : meshes)
        {
            DrawMesh(mesh, state);
        }

        if (state.BoundShader != nullptr)
        {
            state.BoundShader->Unuse();
        }
    }

    void RendererSystem::DrawMesh(MeshComponent& mesh, DrawState& state)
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
            mPlatform->ApplyRenderStates(config->DepthOptions, config->StencilOptions, config->BlendOptions, config->CullFaceOptions);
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

    void RendererSystem::BindShader(IShader* shader, DrawState& state)
    {
        if (shader == state.BoundShader)
        {
            return;
        }

        shader->Use();
        state.BoundShader = shader;

        // A program keeps its uniforms: the camera and the LightBlock binding are set once per frame per shader.
        if (std::find(mFrameUniformShaders.begin(), mFrameUniformShaders.end(), shader) == mFrameUniformShaders.end())
        {
            ApplyCamera(shader, state.Camera);
            ApplyLightBlock(shader);
            mFrameUniformShaders.push_back(shader);
        }
    }

    void RendererSystem::ApplyCamera(IShader* shader, const CameraComponent* camera)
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

    void RendererSystem::ApplyLightBlock(IShader* shader)
    {
        // Only a shader that declares the block, so a custom shader without it doesn't log every frame.
        if (mLightBuffer != nullptr && shader->HasUniformBlock(SHADER_UNIFORM_LIGHT_BLOCK))
        {
            shader->SetUniformBuffer(SHADER_UNIFORM_LIGHT_BLOCK, LIGHT_BLOCK_BINDING_POINT);
        }
    }

    void RendererSystem::UploadLights()
    {
        if (mLightBuffer == nullptr)
        {
            return;
        }

        LightManager::GetInstance().BuildLightBlock(mLightBlock);
        mLightBuffer->SetData(&mLightBlock, sizeof(LightBlockData), UniformBufferRenderMode::Dynamic);
        mLightBuffer->BindLocation(LIGHT_BLOCK_BINDING_POINT);
    }

    void RendererSystem::ApplyDefaultRenderStates()
    {
        mPlatform->ApplyRenderStates(mConfiguration.DepthOptions, mConfiguration.StencilOptions, mConfiguration.BlendOptions, mConfiguration.CullFaceOptions);
    }

    bool RendererSystem::CreateDefaultResources()
    {
        if (mDefaultResourcesCreated)
        {
            return mVertexColorShader != nullptr && mPhongShader != nullptr;
        }

        mDefaultResourcesCreated = true; // Don't retry shaders that didn't compile
        if (BaseResourceManager* resourceManager = GetResourceManager())
        {
            mLightBuffer = resourceManager->CreateUniformBuffer();
            if (mLightBuffer != nullptr)
            {
                mLightBuffer->Allocate(sizeof(LightBlockData));
            }
            else
            {
                IP_ENGINE_ERROR("RendererSystem: failed to create the light buffer, meshes will only get the ambient");
            }
        }

        mVertexColorShader = CreateDefaultShader(DefaultShaderType::VertexColor);
        mPhongShader = CreateDefaultShader(DefaultShaderType::Phong);
        if (mVertexColorShader == nullptr || mPhongShader == nullptr)
        {
            IP_ENGINE_ERROR("RendererSystem: failed to create the default shaders, meshes won't be drawn");
            return false;
        }
        return true;
    }

    IShader* RendererSystem::CreateDefaultShader(DefaultShaderType type)
    {
        ShaderSources sources = mPlatform->GetDefaultShaderSources(type);
        BaseResourceManager* resourceManager = GetResourceManager();
        if (sources.Vertex == nullptr || sources.Fragment == nullptr || resourceManager == nullptr)
        {
            return nullptr;
        }
        return resourceManager->CreateShaderFromSources(sources.Vertex, sources.Fragment);
    }
}
