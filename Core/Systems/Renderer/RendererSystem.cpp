#include <Systems/Renderer/RendererSystem.hpp>
#include <Systems/Renderer/CameraManager.hpp>
#include <Systems/Renderer/LightManager.hpp>
#include <Systems/Renderer/ShaderUniforms.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <ECS/ComponentManager.hpp>
#include <Application/GlobalMemoryManager.hpp>
#include <Logger/Logger.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace CoreEngine
{
    // View position without a camera, matching the shaders' default uViewPosition.
    static const glm::vec3 DEFAULT_VIEW_POSITION = glm::vec3(0.f, 0.f, 1.f);

    // The entity's T when it has one and it is enabled, else null.
    template <typename T>
    static const T* GetEnabledComponent(ECS::EntityID entityID)
    {
        const T* component = ECS::ComponentManager::GetInstance().GetComponentByEntityID<T>(entityID);
        return component != nullptr && component->IsEnabled() ? component : nullptr;
    }

    RendererSystem::RendererSystem(IRendererPlatform* platform)
        : ISystem(ECS::ESystemPriority::Last)
        , mPlatform(platform)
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
        // Every frame starts cleared with the configured ClearBufferColor, even when there is nothing to draw.
        GetRendererCommand()->ClearBuffers(ClearBufferMasks::Color | ClearBufferMasks::Depth);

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

        // Group 1: the opaque meshes, drawn right away. The transparent ones (at most one per MeshConfigComponent)
        // are put aside with their distance to the camera.
        const glm::vec3 viewPosition = state.Camera != nullptr ? state.Camera->GetPosition() : DEFAULT_VIEW_POSITION;
        TransparentDraw* transparentDraws = AllocateTransparentDraws(components.GetComponentCount<MeshConfigComponent>());
        size_t transparentCount = 0;
        for (MeshComponent& mesh : meshes)
        {
            const MeshConfigComponent* config = GetEnabledComponent<MeshConfigComponent>(mesh.GetOwner());
            if (config != nullptr && config->BlendOptions.Enabled && transparentDraws != nullptr)
            {
                transparentDraws[transparentCount++] = {&mesh, config, GetDistanceSquared(mesh, viewPosition)};
                continue;
            }
            DrawMesh(mesh, config, state);
        }

        // Group 2: the transparent meshes by their config's RenderOrder, then from the farthest to the nearest, so
        // each one blends over what is behind it.
        std::sort(transparentDraws, transparentDraws + transparentCount, [](const TransparentDraw& first, const TransparentDraw& second) {
            if (first.Config->RenderOrder != second.Config->RenderOrder)
            {
                return first.Config->RenderOrder < second.Config->RenderOrder;
            }
            return first.DistanceSquared > second.DistanceSquared;
        });
        for (size_t index = 0; index < transparentCount; ++index)
        {
            DrawMesh(*transparentDraws[index].Mesh, transparentDraws[index].Config, state);
        }

        if (state.BoundShader != nullptr)
        {
            state.BoundShader->Unuse();
        }
    }

    void RendererSystem::DrawMesh(MeshComponent& mesh, const MeshConfigComponent* config, DrawState& state)
    {
        if (mesh.IsDirty())
        {
            mesh.UploadToGPU(GetResourceManager());
        }
        if (!mesh.IsUploaded())
        {
            return;
        }

        // No (or a disabled) MeshMaterialComponent: the vertex color shader, no material.
        // Otherwise its shader (the shared Phong shader when it has none) with its MaterialData.
        const MeshMaterialComponent* material = state.HasMaterials ? GetEnabledComponent<MeshMaterialComponent>(mesh.GetOwner()) : nullptr;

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
        ApplyTransform(mesh, state);

        // No config: the renderer's states. A blending mesh tests depth but doesn't write it, so the transparent
        // meshes behind it (drawn before) aren't hidden by it.
        if (config != nullptr)
        {
            DepthOptions depthOptions = config->DepthOptions;
            if (config->BlendOptions.Enabled)
            {
                depthOptions.Operation = DepthOperation::ReadOnly;
            }
            mPlatform->ApplyRenderStates(depthOptions, config->StencilOptions, config->BlendOptions, config->CullFaceOptions);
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
        state.BoundHasModel = shader->HasUniform(SHADER_UNIFORM_MODEL);
        state.BoundHasNormalMatrix = shader->HasUniform(SHADER_UNIFORM_NORMAL_MATRIX);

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
        const glm::mat4 view = camera != nullptr ? camera->GetViewMatrix() : IDENTITY;
        const glm::mat4& projection = camera != nullptr ? camera->GetProjectionMatrix() : IDENTITY;
        const glm::vec3 viewPosition = camera != nullptr ? camera->GetPosition() : DEFAULT_VIEW_POSITION;

        // Only the uniforms the shader declares, so a custom shader without them doesn't log every frame.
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

    void RendererSystem::ApplyTransform(const MeshComponent& mesh, const DrawState& state)
    {
        if (!state.BoundHasModel && !state.BoundHasNormalMatrix)
        {
            return;
        }

        // Set for every mesh: the shader keeps the previous mesh's matrices otherwise.
        static const glm::mat4 IDENTITY_MODEL = glm::mat4(1.f);
        static const glm::mat3 IDENTITY_NORMAL = glm::mat3(1.f);
        const TransformComponent* transform = GetEnabledComponent<TransformComponent>(mesh.GetOwner());

        if (state.BoundHasModel)
        {
            const glm::mat4& model = transform != nullptr ? transform->GetModelMatrix() : IDENTITY_MODEL;
            state.BoundShader->SetUniformMatrix4fv(SHADER_UNIFORM_MODEL, glm::value_ptr(model));
        }
        if (state.BoundHasNormalMatrix)
        {
            const glm::mat3& normalMatrix = transform != nullptr ? transform->GetNormalMatrix() : IDENTITY_NORMAL;
            state.BoundShader->SetUniformMatrix3fv(SHADER_UNIFORM_NORMAL_MATRIX, glm::value_ptr(normalMatrix));
        }
    }

    RendererSystem::TransparentDraw* RendererSystem::AllocateTransparentDraws(size_t count)
    {
        if (count == 0)
        {
            return nullptr;
        }

        // Rebuilt every frame: per-frame memory, released by the Application at the start of the next frame.
        GlobalMemoryManager* globalMemoryManager = GlobalMemoryManager::GetInstance();
        if (globalMemoryManager->IsInitialized())
        {
            void* memory = globalMemoryManager->GetMemoryManager()->AllocateOnPerframe(sizeof(TransparentDraw) * count, alignof(TransparentDraw));
            if (memory != nullptr)
            {
                return static_cast<TransparentDraw*>(memory);
            }
        }

        mTransparentFallback.resize(count);
        return mTransparentFallback.data();
    }

    float RendererSystem::GetDistanceSquared(const MeshComponent& mesh, const glm::vec3& viewPosition)
    {
        glm::vec3 center = mesh.GetBoundsCenter();
        if (const TransformComponent* transform = GetEnabledComponent<TransformComponent>(mesh.GetOwner()))
        {
            center = glm::vec3(transform->GetModelMatrix() * glm::vec4(center, 1.f));
        }
        const glm::vec3 offset = center - viewPosition;
        return glm::dot(offset, offset);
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
