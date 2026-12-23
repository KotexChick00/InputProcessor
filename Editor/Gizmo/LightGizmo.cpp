#include <Editor/Gizmo/LightGizmo.hpp>
#include <Editor/Gizmo/GizmoMeshes.hpp>
#include <Editor/Gizmo/TransformGizmo.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/DirectionalLightComponent.hpp>
#include <Systems/Renderer/Components/SpotLightComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>

namespace Editor
{
    using CoreEngine::MeshComponent;
    using CoreEngine::TransformComponent;

    void LightGizmo::Create(const CoreEngine::RendererConfiguration& rendererConfiguration)
    {
        mActor = CoreEngine::ECS::CreateActor();
        mActor.AddComponent<TransformComponent>();
        mActor.AddComponent<MeshComponent>(GizmoMeshes::MakeLightRays(CoreEngine::ColorRGBA(1.0f, 0.88f, 0.3f)))->SetEnabled(false);

        // Same states as the transform handles: after the scene, without depth test.
        CoreEngine::MeshConfigComponent* config = mActor.AddComponent<CoreEngine::MeshConfigComponent>(rendererConfiguration);
        config->DepthOptions.Enabled = false;
        config->CullFaceOptions.Enabled = false;
        config->BlendOptions.Enabled = true;
        config->BlendOptions.SourceFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::SourceAlpha;
        config->BlendOptions.DestinationFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::OneMinusSourceAlpha;
        config->BlendOptions.SourceAlphaFactorFunc = CoreEngine::BlendAlphaFactorFunc::One;
        config->BlendOptions.DestinationAlphaFactorFunc = CoreEngine::BlendAlphaFactorFunc::OneMinusSourceAlpha;
    }

    void LightGizmo::Update(CoreEngine::Node* node, const CoreEngine::CameraComponent& camera)
    {
        MeshComponent* mesh = mActor.GetComponent<MeshComponent>();
        TransformComponent* gizmoTransform = mActor.GetComponent<TransformComponent>();
        if (mesh == nullptr || gizmoTransform == nullptr)
        {
            return;
        }

        // Only the lights that have a direction: Directional and Spot.
        const CoreEngine::ECS::IComponent* directional = node != nullptr ? node->GetComponent<CoreEngine::DirectionalLightComponent>() : nullptr;
        const CoreEngine::ECS::IComponent* spot = node != nullptr ? node->GetComponent<CoreEngine::SpotLightComponent>() : nullptr;
        const TransformComponent* transform = node != nullptr ? node->GetComponent<TransformComponent>() : nullptr;
        const bool visible = (directional != nullptr && directional->IsEnabled()) || (spot != nullptr && spot->IsEnabled());
        mesh->SetEnabled(visible);
        if (!visible)
        {
            return;
        }

        // Without a TransformComponent the light is at the origin shining down -Z.
        const bool hasTransform = transform != nullptr && transform->IsEnabled();
        const glm::vec3 position = hasTransform ? transform->GetWorldPosition() : glm::vec3(0.0f);
        gizmoTransform->SetPosition(position);
        if (hasTransform)
        {
            gizmoTransform->SetForward(transform->GetForward(), transform->GetUp());
        }
        else
        {
            gizmoTransform->SetRotation(glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        }
        gizmoTransform->SetScale(TransformGizmo::GetScreenScale(camera, position) * 1.3f);
    }
}
