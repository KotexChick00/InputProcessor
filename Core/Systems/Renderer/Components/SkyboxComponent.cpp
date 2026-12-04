#include <Systems/Renderer/Components/SkyboxComponent.hpp>
#include <ECS/ComponentManager.hpp>
#include <Scene/Node.hpp>

namespace CoreEngine
{
    const SkyboxComponent* SkyboxComponent::GetSceneSkybox()
    {
        for (const SkyboxComponent& skybox : ECS::ComponentManager::GetInstance().GetEnabledComponents<SkyboxComponent>())
        {
            if (skybox.CubeMap == nullptr)
            {
                continue;
            }
            const Node* node = Node::FromEntity(skybox.GetOwner());
            if (node != nullptr && node->IsRoot())
            {
                return &skybox;
            }
        }
        return nullptr;
    }
}
