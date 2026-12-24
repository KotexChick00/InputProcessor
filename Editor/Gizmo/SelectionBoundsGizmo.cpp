#include <Editor/Gizmo/SelectionBoundsGizmo.hpp>
#include <Systems/Renderer/Components/CameraComponent.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Skinning/SkinPose.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <algorithm>
#include <cmath>
#include <limits>

namespace Editor
{
    using CoreEngine::ColorRGBA;
    using CoreEngine::MeshComponent;
    using CoreEngine::MeshData;
    using CoreEngine::TransformComponent;

    namespace
    {
        const ColorRGBA BoundsColor(1.0f, 0.6f, 0.1f);
        constexpr float EdgeHalfWidthPixels = 1.0f;

        // The 12 edges of a box, as pairs of corner indices.
        constexpr unsigned int Edges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};

        glm::mat4 GetModelMatrix(const CoreEngine::Node& node)
        {
            const TransformComponent* transform = node.GetComponent<TransformComponent>();
            return transform != nullptr && transform->IsEnabled() ? transform->GetModelMatrix() : glm::mat4(1.0f);
        }

        const MeshComponent* GetEnabledMesh(const CoreEngine::Node& node)
        {
            const MeshComponent* mesh = node.GetComponent<MeshComponent>();
            return mesh != nullptr && mesh->IsEnabled() && !mesh->GetMeshData().IsEmpty() ? mesh : nullptr;
        }

        // Local bounding box of the mesh's positions (non-empty).
        void GetLocalBounds(const MeshComponent& mesh, glm::vec3& minimum, glm::vec3& maximum)
        {
            const std::vector<glm::vec3>& positions = mesh.GetMeshData().Positions;
            minimum = positions.front();
            maximum = minimum;
            for (const glm::vec3& position : positions)
            {
                minimum = glm::min(minimum, position);
                maximum = glm::max(maximum, position);
            }
        }

        glm::vec3 GetCorner(const glm::vec3& minimum, const glm::vec3& maximum, unsigned int corner)
        {
            return glm::vec3((corner & 1) ? maximum.x : minimum.x, (corner & 2) ? maximum.y : minimum.y, (corner & 4) ? maximum.z : minimum.z);
        }

        // A square tube from a to b, halfWidthA wide at a and halfWidthB at b.
        void AddTube(MeshData& mesh, const glm::vec3& a, const glm::vec3& b, float halfWidthA, float halfWidthB)
        {
            const glm::vec3 axis = b - a;
            if (glm::dot(axis, axis) <= 1e-12f)
            {
                return;
            }
            const glm::vec3 direction = glm::normalize(axis);
            const glm::vec3 helper = std::abs(direction.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
            const glm::vec3 u = glm::normalize(glm::cross(direction, helper));
            const glm::vec3 v = glm::cross(direction, u);
            const glm::vec3 sides[4] = {u + v, u - v, -u - v, -u + v};

            const unsigned int first = static_cast<unsigned int>(mesh.Positions.size());
            for (const glm::vec3& side : sides)
            {
                mesh.Positions.push_back(a + side * halfWidthA);
                mesh.Positions.push_back(b + side * halfWidthB);
            }
            mesh.Colors.insert(mesh.Colors.end(), 8, BoundsColor);
            for (unsigned int side = 0; side < 4; ++side)
            {
                const unsigned int next = (side + 1) % 4;
                const unsigned int a0 = first + side * 2;
                const unsigned int b0 = a0 + 1;
                const unsigned int a1 = first + next * 2;
                const unsigned int b1 = a1 + 1;
                mesh.Indices.insert(mesh.Indices.end(), {a0, b0, b1, a0, b1, a1});
            }
        }
    }

    void SelectionBoundsGizmo::Create(const CoreEngine::RendererConfiguration& rendererConfiguration)
    {
        mActor = CoreEngine::ECS::CreateActor();
        mActor.AddComponent<TransformComponent>(); // The mesh is built in world space
        mActor.AddComponent<MeshComponent>()->SetEnabled(false);

        // Opaque with depth test: drawn with the scene, so the transform handles (blended, no depth test) stay on top.
        CoreEngine::MeshConfigComponent* config = mActor.AddComponent<CoreEngine::MeshConfigComponent>(rendererConfiguration);
        config->DepthOptions.Enabled = true;
        config->CullFaceOptions.Enabled = false;
        config->BlendOptions.Enabled = false;
        config->CastShadows = false; // An editor overlay, not part of the scene
    }

    void SelectionBoundsGizmo::Update(const CoreEngine::Node* node, const CoreEngine::CameraComponent& camera, const glm::vec2& viewportSize)
    {
        MeshComponent* mesh = mActor.GetComponent<MeshComponent>();
        if (mesh == nullptr)
        {
            return;
        }

        Corners corners;
        const bool visible = node != nullptr && viewportSize.y > 0.0f && GetWorldCorners(*node, corners);
        mesh->SetEnabled(visible);
        if (!visible)
        {
            return;
        }

        float halfWidths[8];
        for (size_t corner = 0; corner < corners.size(); ++corner)
        {
            halfWidths[corner] = GetWorldPerPixel(camera, corners[corner], viewportSize.y) * EdgeHalfWidthPixels;
        }

        MeshData data;
        data.Positions.reserve(12 * 8);
        data.Colors.reserve(12 * 8);
        data.Indices.reserve(12 * 24);
        for (const auto& edge : Edges)
        {
            AddTube(data, corners[edge[0]], corners[edge[1]], halfWidths[edge[0]], halfWidths[edge[1]]);
        }
        mesh->SetMeshData(std::move(data));
    }

    bool SelectionBoundsGizmo::GetWorldCorners(const CoreEngine::Node& node, Corners& corners)
    {
        const CoreEngine::SkinPose pose = CoreEngine::SkinPose::Collect();
        // Own mesh: its local box, placed by the node's model matrix (an oriented box).
        if (const MeshComponent* mesh = GetEnabledMesh(node))
        {
            // Skinned: the world box of the pose, which the node's own matrix doesn't place
            if (const std::optional<CoreEngine::WorldBox> posed = pose.FindWorldBox(*mesh))
            {
                for (unsigned int corner = 0; corner < 8; ++corner)
                {
                    corners[corner] =
                        GetCorner(posed->Center - posed->HalfSize, posed->Center + posed->HalfSize, corner);
                }
                return true;
            }
            glm::vec3 localMin;
            glm::vec3 localMax;
            GetLocalBounds(*mesh, localMin, localMax);
            const glm::mat4 model = GetModelMatrix(node);
            for (unsigned int corner = 0; corner < 8; ++corner)
            {
                corners[corner] = glm::vec3(model * glm::vec4(GetCorner(localMin, localMax, corner), 1.0f));
            }
            return true;
        }

        // No mesh of its own: the world box around the meshes below it.
        glm::vec3 minimum(std::numeric_limits<float>::max());
        glm::vec3 maximum(std::numeric_limits<float>::lowest());
        bool found = false;
        node.Traverse([&](const CoreEngine::Node& child)
        {
            const MeshComponent* childMesh = GetEnabledMesh(child);
            if (childMesh == nullptr)
            {
                return;
            }
            found = true;
            if (const std::optional<CoreEngine::WorldBox> posed = pose.FindWorldBox(*childMesh))
            {
                minimum = glm::min(minimum, posed->Center - posed->HalfSize);
                maximum = glm::max(maximum, posed->Center + posed->HalfSize);
                return;
            }

            glm::vec3 localMin;
            glm::vec3 localMax;
            GetLocalBounds(*childMesh, localMin, localMax);
            const glm::mat4 model = GetModelMatrix(child);
            for (unsigned int corner = 0; corner < 8; ++corner)
            {
                const glm::vec3 point(model * glm::vec4(GetCorner(localMin, localMax, corner), 1.0f));
                minimum = glm::min(minimum, point);
                maximum = glm::max(maximum, point);
            }
        });
        if (!found)
        {
            return false;
        }

        for (unsigned int corner = 0; corner < 8; ++corner)
        {
            corners[corner] = GetCorner(minimum, maximum, corner);
        }
        return true;
    }

    float SelectionBoundsGizmo::GetWorldPerPixel(const CoreEngine::CameraComponent& camera, const glm::vec3& point, float viewportHeight)
    {
        if (camera.GetProjection() == CoreEngine::CameraProjection::Orthographic)
        {
            return camera.GetOrthographicHeight() / viewportHeight;
        }
        const float distance = std::max(0.01f, glm::dot(point - camera.GetPosition(), camera.GetForward()));
        return 2.0f * distance * std::tan(camera.GetFovY() * 0.5f) / viewportHeight;
    }
}
