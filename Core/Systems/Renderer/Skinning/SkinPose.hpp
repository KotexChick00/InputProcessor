#pragma once
#include <pch.h>
#include <Systems/Renderer/ViewFrustum.hpp>
#include <Systems/Renderer/Skinning/Skin.hpp>
#include <glm/glm.hpp>
#include <optional>
#include <unordered_map>
#include <vector>

namespace CoreEngine
{
    class MeshComponent;
    class Node;

    // The matrices one skinned mesh is drawn with.
    struct SkinPalette
    {
        std::vector<glm::mat4>
            JointMatrices;     // Joint's world matrix * its inverse bind matrix, in the mesh's vertex space
        bool Mirrored = false; // The lowest node above all joints (or the joint that is) turns the winding around
        glm::mat4 MeshWorld = glm::mat4(1.f); // Of the mesh's own node, the matrix of a joint that is missing
    };

    // What the matrices of a skinned mesh come from: meshes with the same source are drawn with the same ones.
    struct SkinSource
    {
        const CoreEngine::Skin* Skin = nullptr;
        glm::mat4 MeshWorld = glm::mat4(1.f); // Of the mesh's own node
    };

    // Where the joints of the scene are at one moment. The renderer and the Editor's picking both work from it, so what is
    // clicked is what is seen.
    class CORE_API SkinPose
    {
    public:
        // Reads every JointComponent. The result holds matrices only: it doesn't change when the scene does.
        static SkinPose Collect();

        // One matrix per inverse bind matrix of skin. A joint no node is gets meshWorld, the mesh's own node's matrix, which
        // leaves its vertices in the bind pose.
        SkinPalette GetPalette(const Skin& skin, const glm::mat4& meshWorld) const;
        // Null when the mesh isn't drawn skinned: without a skin (or one with more than MAX_SKIN_JOINTS joints) or joint
        // arrays, or with a shader of its own.
        static std::optional<SkinSource> FindSource(const MeshComponent& mesh);
        // The matrices the mesh is drawn with. Null when it isn't drawn skinned (FindSource).
        std::optional<SkinPalette> FindPalette(const MeshComponent& mesh) const;
        // The world box of the mesh as its joints place it. Null when the mesh isn't drawn skinned (FindPalette).
        std::optional<WorldBox> FindWorldBox(const MeshComponent& mesh) const;
        // Around the box of every joint's vertices (MeshComponent::GetJointBoxes), moved by that joint's matrix. A skinned
        // vertex is a weighted average of those moved points, so it is inside.
        static WorldBox GetBounds(const MeshComponent& mesh, const SkinPalette& palette, const glm::mat4& meshWorld);

    private:
        struct Joint
        {
            unsigned int Index = 0;
            glm::mat4 World = glm::mat4(1.f);
        };

        struct SkinJoints
        {
            std::vector<Joint> Joints;
            bool Mirrored = false;
        };

        std::unordered_map<const Skin*, SkinJoints> mSkins;
    };
}
