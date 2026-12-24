#include <Systems/Renderer/Skinning/SkinBuffers.hpp>
#include <Systems/Renderer/ShaderUniforms.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Skinning/SkinPose.hpp>
#include <Systems/Renderer/Skinning/SkinnedMeshComponent.hpp>

namespace CoreEngine
{
    static constexpr size_t JOINT_BLOCK_SIZE = MAX_SKIN_JOINTS * sizeof(glm::mat4);

    // A buffer the size of the JointBlock, for MAX_SKIN_JOINTS matrices. Null when it can't be created.
    static Unique<IUniformBuffer> CreateJointBuffer(BaseResourceManager& resourceManager)
    {
        Unique<IUniformBuffer> buffer(resourceManager.CreateUniformBuffer());
        if (buffer != nullptr)
        {
            buffer->Allocate(JOINT_BLOCK_SIZE);
        }
        return buffer;
    }

    static void SetJoints(IUniformBuffer& buffer, const std::vector<glm::mat4>& matrices)
    {
        // SetData only reads from the pointer
        buffer.SetData(const_cast<glm::mat4*>(matrices.data()), JOINT_BLOCK_SIZE, UniformBufferRenderMode::Dynamic);
    }

    void SkinBuffers::Update(ECS::ComponentView<MeshComponent>& meshes, BaseResourceManager& resourceManager)
    {
        mDraws.clear();
        for (auto& [skin, buffers] : mBuffers)
        {
            for (Buffer& buffer : buffers)
            {
                buffer.Matrices.clear();
            }
        }

        if (!ECS::ComponentManager::GetInstance().GetEnabledComponents<SkinnedMeshComponent>().Empty())
        {
            const SkinPose pose = SkinPose::Collect();
            // What is made once per source: the primitives of a model share their skin and, as a rule, their node's place
            struct Posed
            {
                SkinSource Source;
                SkinPalette Palette;
                IUniformBuffer* Joints = nullptr;
            };
            std::vector<Posed> posed;
            for (const MeshComponent& mesh : meshes)
            {
                const std::optional<SkinSource> source = SkinPose::FindSource(mesh);
                if (!source.has_value())
                {
                    continue;
                }

                auto found = std::ranges::find_if(posed, [&source](const Posed& each) {
                    return each.Source.Skin == source->Skin && each.Source.MeshWorld == source->MeshWorld;
                });
                if (found == posed.end())
                {
                    SkinPalette palette = pose.GetPalette(*source->Skin, source->MeshWorld);
                    // An index past the skin reads the mesh node's matrix, as a missing joint does
                    palette.JointMatrices.resize(MAX_SKIN_JOINTS, palette.MeshWorld);
                    IUniformBuffer* joints = Upload(*source->Skin, palette.JointMatrices, resourceManager);
                    posed.push_back({*source, std::move(palette), joints});
                    found = std::prev(posed.end());
                }
                if (found->Joints == nullptr)
                {
                    continue;
                }

                SkinnedDraw draw;
                draw.Joints = found->Joints;
                draw.Bounds = SkinPose::GetBounds(mesh, found->Palette, found->Palette.MeshWorld);
                draw.Mirrored = found->Palette.Mirrored;
                mDraws.emplace(&mesh, draw);
            }
        }

        for (auto entry = mBuffers.begin(); entry != mBuffers.end();)
        {
            std::erase_if(entry->second, [](const Buffer& buffer) { return buffer.Matrices.empty(); });
            entry = entry->second.empty() ? mBuffers.erase(entry) : std::next(entry);
        }
    }

    IUniformBuffer* SkinBuffers::Upload(
        const Skin& skin, const std::vector<glm::mat4>& matrices, BaseResourceManager& resourceManager
    )
    {
        std::vector<Buffer>& buffers = mBuffers[&skin];
        Buffer* unused = nullptr;
        for (Buffer& buffer : buffers)
        {
            if (buffer.Matrices == matrices)
            {
                return buffer.Data.get();
            }
            if (unused == nullptr && buffer.Matrices.empty())
            {
                unused = &buffer;
            }
        }
        if (unused == nullptr)
        {
            Unique<IUniformBuffer> data = CreateJointBuffer(resourceManager);
            if (data == nullptr)
            {
                return nullptr;
            }
            unused = &buffers.emplace_back(Buffer{std::move(data), {}});
        }
        unused->Matrices = matrices;
        SetJoints(*unused->Data, matrices);
        return unused->Data.get();
    }

    void SkinBuffers::BindIdentity(BaseResourceManager& resourceManager)
    {
        if (mIdentity == nullptr)
        {
            mIdentity = CreateJointBuffer(resourceManager);
            if (mIdentity == nullptr)
            {
                return;
            }
            SetJoints(*mIdentity, std::vector<glm::mat4>(MAX_SKIN_JOINTS, glm::mat4(1.f)));
        }
        mIdentity->BindLocation(JOINT_BLOCK_BINDING_POINT);
    }

    const SkinnedDraw* SkinBuffers::Find(const MeshComponent& mesh) const
    {
        const auto draw = mDraws.find(&mesh);
        return draw != mDraws.end() ? &draw->second : nullptr;
    }
}
