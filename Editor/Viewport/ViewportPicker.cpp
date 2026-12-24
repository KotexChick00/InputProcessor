#include <Editor/Viewport/ViewportPicker.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Skinning/SkinPose.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <algorithm>
#include <cmath>
#include <limits>

namespace Editor
{
    using CoreEngine::Node;

    Node* ViewportPicker::Pick(Node& root, const CoreEngine::CameraComponent& camera, const glm::vec2& mouse, const glm::vec2& viewportSize)
    {
        glm::vec3 origin;
        glm::vec3 direction;
        if (!GetMouseRay(camera, mouse, viewportSize, origin, direction))
        {
            return nullptr;
        }

        Node* closest = nullptr;
        float closestDistance = std::numeric_limits<float>::max();
        const CoreEngine::SkinPose pose = CoreEngine::SkinPose::Collect();
        root.Traverse([&](Node& node)
        {
            const CoreEngine::MeshComponent* mesh = node.GetComponent<CoreEngine::MeshComponent>();
            if (mesh == nullptr || !mesh->IsEnabled() || mesh->GetMeshData().IsEmpty())
            {
                return;
            }
            const auto keepClosest = [&](float distance) {
                if (distance >= 0.0f && distance < closestDistance)
                {
                    closestDistance = distance;
                    closest = &node;
                }
            };
            // A skinned mesh is where its joints put it: the world box of the pose
            if (const std::optional<CoreEngine::WorldBox> posed = pose.FindWorldBox(*mesh))
            {
                const glm::vec3 reach = posed->HalfSize + glm::vec3(0.001f);
                keepClosest(IntersectBox(origin, direction, posed->Center - reach, posed->Center + reach));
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
            float distance = -1.0f;
            if (CoreEngine::TransformComponent::HasInverse(glm::mat3(model)))
            {
                const glm::mat4 inverseModel = glm::inverse(model);
                // The local direction isn't normalized, so the hit parameter stays a world distance.
                const glm::vec3 localOrigin(inverseModel * glm::vec4(origin, 1.0f));
                const glm::vec3 localDirection(inverseModel * glm::vec4(direction, 0.0f));
                distance = IntersectBox(localOrigin, localDirection, boxMin, boxMax);
            }
            else
            {
                // Flattened by a scale of 0, there is no way into the mesh's space: test its box in the world.
                glm::vec3 worldMin(std::numeric_limits<float>::max());
                glm::vec3 worldMax(std::numeric_limits<float>::lowest());
                for (int corner = 0; corner < 8; ++corner)
                {
                    const glm::vec3 local(
                        (corner & 1) != 0 ? boxMax.x : boxMin.x,
                        (corner & 2) != 0 ? boxMax.y : boxMin.y,
                        (corner & 4) != 0 ? boxMax.z : boxMin.z
                    );
                    const glm::vec3 world(model * glm::vec4(local, 1.0f));
                    worldMin = glm::min(worldMin, world);
                    worldMax = glm::max(worldMax, world);
                }
                distance = IntersectBox(origin, direction, worldMin - glm::vec3(0.001f), worldMax + glm::vec3(0.001f));
            }
            keepClosest(distance);
        });
        return closest;
    }

    bool ViewportPicker::GetMouseRay(const CoreEngine::CameraComponent& camera, const glm::vec2& mouse, const glm::vec2& viewportSize, glm::vec3& origin, glm::vec3& direction)
    {
        if (viewportSize.x <= 0.0f || viewportSize.y <= 0.0f)
        {
            return false;
        }
        const glm::vec2 ndc(2.0f * mouse.x / viewportSize.x - 1.0f, 1.0f - 2.0f * mouse.y / viewportSize.y);
        const glm::mat4 inverseViewProjection = glm::inverse(camera.GetProjectionMatrix() * camera.GetViewMatrix());
        glm::vec4 nearPoint = inverseViewProjection * glm::vec4(ndc, -1.0f, 1.0f);
        glm::vec4 farPoint = inverseViewProjection * glm::vec4(ndc, 1.0f, 1.0f);
        nearPoint /= nearPoint.w;
        farPoint /= farPoint.w;
        origin = glm::vec3(nearPoint);
        direction = glm::normalize(glm::vec3(farPoint) - origin);
        return true;
    }

    bool ViewportPicker::WorldToScreen(const CoreEngine::CameraComponent& camera, const glm::vec3& point, const glm::vec2& viewportSize, glm::vec2& screen)
    {
        const glm::vec4 clip = camera.GetProjectionMatrix() * camera.GetViewMatrix() * glm::vec4(point, 1.0f);
        if (clip.w <= 1e-5f)
        {
            return false;
        }
        const glm::vec2 ndc = glm::vec2(clip) / clip.w;
        screen = glm::vec2((ndc.x + 1.0f) * 0.5f * viewportSize.x, (1.0f - ndc.y) * 0.5f * viewportSize.y);
        return true;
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
        // From inside the box the distance is to where the ray leaves it: at 0 the box of a room would hide all that
        // is in the room.
        return tMin > 0.0f ? tMin : tMax;
    }
}
