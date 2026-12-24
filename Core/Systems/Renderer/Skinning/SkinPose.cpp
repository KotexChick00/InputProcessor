#include <Systems/Renderer/Skinning/SkinPose.hpp>
#include <ECS/ECS.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Skinning/JointComponent.hpp>
#include <Systems/Renderer/Skinning/SkinnedMeshComponent.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <limits>

namespace CoreEngine
{
    // The entity's component when it is enabled, null otherwise.
    template <typename T>
    static const T* FindEnabled(ECS::EntityID entity)
    {
        const T* component = ECS::ComponentManager::GetInstance().GetComponentByEntityID<T>(entity);
        return component != nullptr && component->IsEnabled() ? component : nullptr;
    }

    SkinPose SkinPose::Collect()
    {
        SkinPose pose;
        for (const JointComponent& component : ECS::ComponentManager::GetInstance().GetAllComponents<JointComponent>())
        {
            Joint joint;
            const TransformComponent* transform = FindEnabled<TransformComponent>(component.GetOwner());
            const Node* node = Node::FromEntity(component.GetOwner());
            for (const Node* parent = node != nullptr ? node->GetParent() : nullptr; parent != nullptr;
                 parent = parent->GetParent())
            {
                ++joint.Depth;
                // A node without a transform stands where its nearest ancestor with one does
                if (transform == nullptr)
                {
                    transform = FindEnabled<TransformComponent>(parent->GetEntityID());
                }
            }
            joint.World = transform != nullptr ? transform->GetModelMatrix() : glm::mat4(1.f);

            for (const JointBinding& binding : component.GetBindings())
            {
                if (binding.Skin != nullptr)
                {
                    joint.Index = binding.Index;
                    pose.mJoints[binding.Skin.get()].push_back(joint);
                }
            }
        }
        return pose;
    }

    SkinPalette SkinPose::GetPalette(const Skin& skin, const glm::mat4& meshWorld) const
    {
        SkinPalette palette;
        palette.MeshWorld = meshWorld;
        palette.JointMatrices.assign(skin.InverseBindMatrices.size(), meshWorld);
        const auto joints = mJoints.find(&skin);
        if (joints == mJoints.end())
        {
            return palette;
        }

        size_t highest = std::numeric_limits<size_t>::max();
        for (const Joint& joint : joints->second)
        {
            if (joint.Index >= palette.JointMatrices.size())
            {
                continue;
            }
            palette.JointMatrices[joint.Index] = joint.World * skin.InverseBindMatrices[joint.Index];
            if (joint.Depth < highest)
            {
                highest = joint.Depth;
                palette.Mirrored = glm::determinant(glm::mat3(joint.World)) < 0.f;
            }
        }
        return palette;
    }

    std::optional<SkinPalette> SkinPose::FindPalette(const MeshComponent& mesh) const
    {
        const SkinnedMeshComponent* skinned = FindEnabled<SkinnedMeshComponent>(mesh.GetOwner());
        if (skinned == nullptr || skinned->GetSkin() == nullptr || !mesh.GetMeshData().HasJoints() ||
            skinned->GetSkin()->InverseBindMatrices.size() > MAX_SKIN_JOINTS)
        {
            return std::nullopt;
        }
        const MeshMaterialComponent* material = FindEnabled<MeshMaterialComponent>(mesh.GetOwner());
        if (material != nullptr && material->GetShader() != nullptr)
        {
            return std::nullopt;
        }

        const TransformComponent* transform = FindEnabled<TransformComponent>(mesh.GetOwner());
        const glm::mat4 meshWorld = transform != nullptr ? transform->GetModelMatrix() : glm::mat4(1.f);
        return GetPalette(*skinned->GetSkin(), meshWorld);
    }

    std::optional<WorldBox> SkinPose::FindWorldBox(const MeshComponent& mesh) const
    {
        const std::optional<SkinPalette> palette = FindPalette(mesh);
        if (!palette.has_value())
        {
            return std::nullopt;
        }
        return GetBounds(mesh, *palette, palette->MeshWorld);
    }

    WorldBox SkinPose::GetBounds(const MeshComponent& mesh, const SkinPalette& palette, const glm::mat4& meshWorld)
    {
        if (mesh.GetJointBoxes().empty())
        {
            return WorldBox::FromMesh(meshWorld, mesh.GetBoundsCenter(), mesh.GetBoundsHalfSize());
        }

        glm::vec3 minimum(std::numeric_limits<float>::max());
        glm::vec3 maximum(std::numeric_limits<float>::lowest());
        for (const JointBox& box : mesh.GetJointBoxes())
        {
            const glm::mat4& joint =
                box.Joint < palette.JointMatrices.size() ? palette.JointMatrices[box.Joint] : meshWorld;
            const WorldBox moved = WorldBox::FromMesh(joint, box.Center, box.HalfSize);
            minimum = glm::min(minimum, moved.Center - moved.HalfSize);
            maximum = glm::max(maximum, moved.Center + moved.HalfSize);
        }
        WorldBox bounds;
        bounds.Center = (minimum + maximum) * 0.5f;
        bounds.HalfSize = (maximum - minimum) * 0.5f;
        return bounds;
    }
}
