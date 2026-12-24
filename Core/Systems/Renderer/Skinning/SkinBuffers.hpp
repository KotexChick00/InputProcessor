#pragma once
#include <pch.h>
#include <ECS/ComponentManager.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>
#include <Systems/Renderer/ViewFrustum.hpp>
#include <Systems/Renderer/Skinning/Skin.hpp>
#include <glm/glm.hpp>
#include <unordered_map>
#include <vector>

namespace CoreEngine
{
    class MeshComponent;

    // What one skinned mesh is drawn with in a frame.
    struct SkinnedDraw
    {
        IUniformBuffer* Joints = nullptr; // Its JointBlock
        WorldBox Bounds;                  // Around the posed mesh
        bool Mirrored = false;            // The skeleton turns the winding around
    };

    // The joint matrices of the skinned meshes, in the uniform buffers of the shaders' JointBlock. The RendererSystem
    // fills them once per frame, for the shadow maps and the picture. Meshes of one skin whose matrices are the same
    // share a buffer (they differ only where a joint is missing: that one is the mesh's own node's matrix).
    class SkinBuffers
    {
    public:
        // Uploads the matrices of the skinned meshes among meshes, and frees the buffers no mesh uses anymore.
        void Update(ECS::ComponentView<MeshComponent>& meshes, BaseResourceManager& resourceManager);
        // Binds a buffer of identity matrices at JOINT_BLOCK_BINDING_POINT: a shader with a JointBlock draws with a
        // buffer there, also when nothing is skinned.
        void BindIdentity(BaseResourceManager& resourceManager);
        // Of the last Update. Null when the mesh isn't drawn skinned (SkinPose::FindPalette).
        const SkinnedDraw* Find(const MeshComponent& mesh) const;

    private:
        struct Buffer
        {
            Unique<IUniformBuffer> Data;
            std::vector<glm::mat4> Matrices; // What was uploaded this frame, empty for one not used yet
        };

        // The buffer of the skin that holds the matrices, uploaded when none does yet. Null when it can't be created.
        IUniformBuffer* Upload(
            const Skin& skin, const std::vector<glm::mat4>& matrices, BaseResourceManager& resourceManager
        );

    private:
        std::unordered_map<const Skin*, std::vector<Buffer>> mBuffers;
        std::unordered_map<const MeshComponent*, SkinnedDraw> mDraws; // Rebuilt every Update
        Unique<IUniformBuffer> mIdentity;
    };
}
