#include <Editor/Gizmo/LightGizmo.hpp>
#include <Editor/Gizmo/GizmoMeshes.hpp>
#include <Editor/Gizmo/TransformGizmo.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/LightComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>

namespace Editor
{
    using CoreEngine::LightComponent;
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

        const LightComponent* light = node != nullptr ? node->GetComponent<LightComponent>() : nullptr;
        const TransformComponent* transform = node != nullptr ? node->GetComponent<TransformComponent>() : nullptr;
        const bool visible = light != nullptr && light->IsEnabled() && light->Type != CoreEngine::LightType::Point;
        mesh->SetEnabled(visible);
        if (!visible)
        {
            return;
        }

        // Without a TransformComponent the light is at the origin shining down -Z.
        const bool hasTransform = transform != nullptr && transform->IsEnabled();
        const glm::vec3 position = hasTransform ? transform->GetWorldPosition() : glm::vec3(0.0f);
        gizmoTransform->SetPosition(position);
        gizmoTransform->SetRotation(hasTransform ? transform->GetWorldRotation() : glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        gizmoTransform->SetScale(TransformGizmo::GetScreenScale(camera, position) * 1.3f);
    }
}
