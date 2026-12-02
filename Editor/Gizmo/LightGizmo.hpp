#pragma once
#include <ECS/ECS.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>

namespace CoreEngine
{
    class CameraComponent;
}

namespace Editor
{
    // Shows where the selected light shines: yellow rays along its forward (-Z of its TransformComponent), drawn over
    // the scene, for a DirectionalLightComponent or SpotLightComponent. An editor actor outside the scene tree.
    class LightGizmo
    {
    public:
        void Create(const CoreEngine::RendererConfiguration& rendererConfiguration);
        // Every frame: follows node's light, hidden when it has neither (a Point light has no direction).
        void Update(CoreEngine::Node* node, const CoreEngine::CameraComponent& camera);

    private:
        CoreEngine::ECS::Actor mActor;
    };
}
