#include <Editor/Gizmo/GridGizmo.hpp>
#include <Editor/Gizmo/GridShader.hpp>
#include <ECS/SystemManager.hpp>
#include <Logger/Logger.hpp>
#include <Systems/Renderer/RendererSystem.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>
#include <Systems/Transform/TransformComponent.hpp>

namespace Editor
{
    using CoreEngine::MeshComponent;
    using CoreEngine::TransformComponent;

    namespace
    {
        // Square of side 2 on the XZ plane, centered on the origin (scaled to the camera's far clip).
        CoreEngine::MeshData MakeQuad()
        {
            CoreEngine::MeshData data;
            data.Positions = {{-1.0f, 0.0f, -1.0f}, {1.0f, 0.0f, -1.0f}, {1.0f, 0.0f, 1.0f}, {-1.0f, 0.0f, 1.0f}};
            data.Indices = {0, 1, 2, 0, 2, 3};
            return data;
        }

        CoreEngine::IShader* CreateGridShader()
        {
            CoreEngine::RendererSystem* renderer = CoreEngine::ECS::SystemManager::GetInstance().GetSystem<CoreEngine::RendererSystem>();
            CoreEngine::BaseResourceManager* resources = renderer != nullptr ? renderer->GetResourceManager() : nullptr;
            return resources != nullptr ? resources->CreateShaderFromSources(GRID_VERTEX_SHADER, GRID_FRAGMENT_SHADER) : nullptr;
        }
    }

    void GridGizmo::Create(const CoreEngine::RendererConfiguration& rendererConfiguration)
    {
        CoreEngine::IShader* shader = CreateGridShader(); // Owned by the resource manager
        mHasShader = shader != nullptr;
        if (!mHasShader)
        {
            IP_CLIENT_WARN("The grid shader couldn't be created: the ground grid is hidden");
            return;
        }

        mActor = CoreEngine::ECS::CreateActor();
        mActor.AddComponent<TransformComponent>();
        mActor.AddComponent<MeshComponent>(MakeQuad())->SetEnabled(false);
        // The shader has no material uniforms.
        mActor.AddComponent<CoreEngine::MeshMaterialComponent>(shader, nullptr);

        // Blended over the scene with depth test (the renderer makes a blended mesh read-only in depth); first among
        // the blended meshes, so the transform handles (no depth test) are drawn over it.
        CoreEngine::MeshConfigComponent* config = mActor.AddComponent<CoreEngine::MeshConfigComponent>(rendererConfiguration);
        config->DepthOptions.Enabled = true;
        config->DepthOptions.PassFunc = CoreEngine::DepthPassFunc::LessEqual;
        config->CullFaceOptions.Enabled = false; // Seen from below the ground too
        config->BlendOptions.Enabled = true;
        config->BlendOptions.SourceFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::SourceAlpha;
        config->BlendOptions.DestinationFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::OneMinusSourceAlpha;
        config->BlendOptions.SourceAlphaFactorFunc = CoreEngine::BlendAlphaFactorFunc::One;
        config->BlendOptions.DestinationAlphaFactorFunc = CoreEngine::BlendAlphaFactorFunc::OneMinusSourceAlpha;
        config->RenderOrder = -1;
    }

    void GridGizmo::Update(const CoreEngine::CameraComponent& camera)
    {
        if (!mHasShader)
        {
            return;
        }
        MeshComponent* mesh = mActor.GetComponent<MeshComponent>();
        TransformComponent* transform = mActor.GetComponent<TransformComponent>();
        if (mesh == nullptr || transform == nullptr)
        {
            return;
        }

        mesh->SetEnabled(mVisible);
        if (!mVisible)
        {
            return;
        }

        // Under the camera, as wide as it can see: the shader fades the lines long before the edges.
        const glm::vec3 position = camera.GetPosition();
        transform->SetPosition(glm::vec3(position.x, 0.0f, position.z));
        transform->SetScale(glm::vec3(camera.GetFarClip(), 1.0f, camera.GetFarClip()));
    }
}
