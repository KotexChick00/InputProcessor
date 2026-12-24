#include <Editor/Scene/NodeBounds.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Skinning/SkinPose.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <limits>

namespace Editor
{
    bool NodeBounds::GetWorldBounds(const CoreEngine::Node& node, glm::vec3& minimum, glm::vec3& maximum)
    {
        glm::vec3 low(std::numeric_limits<float>::max());
        glm::vec3 high(std::numeric_limits<float>::lowest());
        bool found = false;
        const CoreEngine::SkinPose pose = CoreEngine::SkinPose::Collect();
        node.Traverse([&](const CoreEngine::Node& current)
        {
            const CoreEngine::MeshComponent* mesh = current.GetComponent<CoreEngine::MeshComponent>();
            if (mesh == nullptr || !mesh->IsEnabled() || mesh->GetMeshData().IsEmpty())
            {
                return;
            }
            found = true;
            if (const std::optional<CoreEngine::WorldBox> posed = pose.FindWorldBox(*mesh))
            {
                low = glm::min(low, posed->Center - posed->HalfSize);
                high = glm::max(high, posed->Center + posed->HalfSize);
                return;
            }

            const CoreEngine::TransformComponent* transform = current.GetComponent<CoreEngine::TransformComponent>();
            const glm::mat4 model = transform != nullptr && transform->IsEnabled() ? transform->GetModelMatrix() : glm::mat4(1.0f);
            for (const glm::vec3& position : mesh->GetMeshData().Positions)
            {
                const glm::vec3 point(model * glm::vec4(position, 1.0f));
                low = glm::min(low, point);
                high = glm::max(high, point);
            }
        });

        if (found)
        {
            minimum = low;
            maximum = high;
        }
        return found;
    }
}
