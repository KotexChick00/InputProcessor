#include <Editor/Viewport/ViewportPicker.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <algorithm>
#include <cmath>
#include <limits>

namespace Editor
{
    using CoreEngine::Node;

    Node* ViewportPicker::Pick(Node& root, const CoreEngine::CameraComponent& camera, const glm::vec2& mouse, const glm::vec2& viewportSize)
    {
        if (viewportSize.x <= 0.0f || viewportSize.y <= 0.0f)
        {
            return nullptr;
        }

        const glm::vec2 ndc(2.0f * mouse.x / viewportSize.x - 1.0f, 1.0f - 2.0f * mouse.y / viewportSize.y);
        const glm::mat4 inverseViewProjection = glm::inverse(camera.GetProjectionMatrix() * camera.GetViewMatrix());
        glm::vec4 nearPoint = inverseViewProjection * glm::vec4(ndc, -1.0f, 1.0f);
        glm::vec4 farPoint = inverseViewProjection * glm::vec4(ndc, 1.0f, 1.0f);
        nearPoint /= nearPoint.w;
        farPoint /= farPoint.w;
        const glm::vec3 origin(nearPoint);
        const glm::vec3 direction = glm::normalize(glm::vec3(farPoint) - origin);

        Node* closest = nullptr;
        float closestDistance = std::numeric_limits<float>::max();
        root.Traverse([&](Node& node)
        {
            const CoreEngine::MeshComponent* mesh = node.GetComponent<CoreEngine::MeshComponent>();
            if (mesh == nullptr || !mesh->IsEnabled() || mesh->GetMeshData().IsEmpty())
            {
                return;
            }

            glm::vec3 boxMin(std::numeric_limits<float>::max());
            glm::vec3 boxMax(std::numeric_limits<float>::lowest());
            for (const glm::vec3& position : mesh->GetMeshData().Positions)
            {
                boxMin = glm::min(boxMin, position);
                boxMax = glm::max(boxMax, position);
            }
            // Flat meshes (planes) still get a thin box.
            boxMin -= glm::vec3(0.001f);
            boxMax += glm::vec3(0.001f);

            const CoreEngine::TransformComponent* transform = node.GetComponent<CoreEngine::TransformComponent>();
            const glm::mat4 model = transform != nullptr && transform->IsEnabled() ? transform->GetModelMatrix() : glm::mat4(1.0f);
            const glm::mat4 inverseModel = glm::inverse(model);
            // The local direction isn't normalized, so the hit parameter stays a world distance.
            const glm::vec3 localOrigin(inverseModel * glm::vec4(origin, 1.0f));
            const glm::vec3 localDirection(inverseModel * glm::vec4(direction, 0.0f));

            const float distance = IntersectBox(localOrigin, localDirection, boxMin, boxMax);
            if (distance >= 0.0f && distance < closestDistance)
            {
                closestDistance = distance;
                closest = &node;
            }
        });
        return closest;
    }

    float ViewportPicker::IntersectBox(const glm::vec3& origin, const glm::vec3& direction, const glm::vec3& boxMin, const glm::vec3& boxMax)
    {
        float tMin = 0.0f;
        float tMax = std::numeric_limits<float>::max();
        for (int axis = 0; axis < 3; ++axis)
        {
            if (std::abs(direction[axis]) < 1e-8f)
            {
                if (origin[axis] < boxMin[axis] || origin[axis] > boxMax[axis])
                {
                    return -1.0f;
                }
                continue;
            }
            float t1 = (boxMin[axis] - origin[axis]) / direction[axis];
            float t2 = (boxMax[axis] - origin[axis]) / direction[axis];
            if (t1 > t2)
            {
                std::swap(t1, t2);
            }
            tMin = std::max(tMin, t1);
            tMax = std::min(tMax, t2);
            if (tMin > tMax)
            {
                return -1.0f;
            }
        }
        return tMin;
    }
}
