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

    // The world matrix of the node's entity. One without a transform stands where its nearest ancestor with one does.
    static glm::mat4 FindWorld(ECS::EntityID entity, const Node* node)
    {
        const TransformComponent* transform = FindEnabled<TransformComponent>(entity);
        for (const Node* parent = node != nullptr ? node->GetParent() : nullptr;
             transform == nullptr && parent != nullptr;
             parent = parent->GetParent())
        {
            transform = FindEnabled<TransformComponent>(parent->GetEntityID());
        }
        return transform != nullptr ? transform->GetModelMatrix() : glm::mat4(1.f);
    }

    static size_t CountParents(const Node* node)
    {
        size_t count = 0;
        for (const Node* parent = node->GetParent(); parent != nullptr; parent = parent->GetParent())
        {
            ++count;
        }
        return count;
    }

    // The lowest node that is above both or is one of them, null for nodes of different trees.
    static const Node* FindCommonAncestor(const Node* first, const Node* second)
    {
        size_t firstDepth = CountParents(first);
        size_t secondDepth = CountParents(second);
        for (; firstDepth > secondDepth; --firstDepth)
        {
            first = first->GetParent();
        }
        for (; secondDepth > firstDepth; --secondDepth)
        {
            second = second->GetParent();
        }
        while (first != second)
        {
            first = first->GetParent();
            second = second->GetParent();
        }
        return first;
    }

    SkinPose SkinPose::Collect()
    {
        SkinPose pose;
        // Per skin, the lowest node above all the joint nodes seen so far
        std::unordered_map<const Skin*, const Node*> tops;
        for (const JointComponent& component : ECS::ComponentManager::GetInstance().GetAllComponents<JointComponent>())
        {
            const Node* node = Node::FromEntity(component.GetOwner());
            Joint joint;
            joint.World = FindWorld(component.GetOwner(), node);

            for (const JointBinding& binding : component.GetBindings())
            {
                if (binding.Skin == nullptr || binding.Index >= binding.Skin->InverseBindMatrices.size())
                {
                    continue;
                }
                joint.Index = binding.Index;
                pose.mSkins[binding.Skin.get()].Joints.push_back(joint);
                if (node != nullptr)
                {
                    const auto [top, isFirst] = tops.try_emplace(binding.Skin.get(), node);
                    if (!isFirst && top->second != nullptr)
                    {
                        top->second = FindCommonAncestor(top->second, node);
                    }
                }
            }
        }

        // glTF: the sign of that node's determinant says which side of a skinned triangle is its front
        // NOLINTNEXTLINE(bugprone-nondeterministic-pointer-iteration-order): each skin is set on its own, any order
        for (const auto& [skin, top] : tops)
        {
            if (top != nullptr)
            {
                pose.mSkins[skin].Mirrored = glm::determinant(glm::mat3(FindWorld(top->GetEntityID(), top))) < 0.f;
            }
        }
        return pose;
    }

    SkinPalette SkinPose::GetPalette(const Skin& skin, const glm::mat4& meshWorld) const
    {
        SkinPalette palette;
        palette.MeshWorld = meshWorld;
        palette.JointMatrices.assign(skin.InverseBindMatrices.size(), meshWorld);
        const auto found = mSkins.find(&skin);
        if (found == mSkins.end())
        {
            return palette;
        }

        for (const Joint& joint : found->second.Joints)
        {
            palette.JointMatrices[joint.Index] = joint.World * skin.InverseBindMatrices[joint.Index];
        }
        palette.Mirrored = found->second.Mirrored;
        return palette;
    }

    std::optional<SkinSource> SkinPose::FindSource(const MeshComponent& mesh)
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
        return SkinSource{skinned->GetSkin().get(), meshWorld};
    }

    std::optional<SkinPalette> SkinPose::FindPalette(const MeshComponent& mesh) const
    {
        const std::optional<SkinSource> source = FindSource(mesh);
        if (!source.has_value())
        {
            return std::nullopt;
        }
        return GetPalette(*source->Skin, source->MeshWorld);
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
