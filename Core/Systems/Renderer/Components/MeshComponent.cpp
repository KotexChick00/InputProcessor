#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>
#include <Logger/Logger.hpp>
#include <map>

namespace CoreEngine
{
    // Uploads one float attribute (componentCount floats per vertex), or disables it when empty.
    template <typename T>
    static void UploadMeshAttribute(IVertexBuffer* vertexBuffer, unsigned int location, std::vector<T>& values, unsigned int componentCount)
    {
        if (values.empty())
        {
            vertexBuffer->Bind();
            vertexBuffer->DisableAttrib(location);
            vertexBuffer->UnBind();
            return;
        }

        vertexBuffer->SetData(location, values.data(), static_cast<unsigned int>(values.size() * sizeof(T)), componentCount, static_cast<unsigned int>(sizeof(T)));
    }

    MeshComponent::MeshComponent(MeshData meshData)
    {
        SetMeshData(std::move(meshData));
    }

    MeshComponent::~MeshComponent()
    {
        ReleaseGPUBuffers();
    }

    void MeshComponent::SetMeshData(MeshData meshData)
    {
        mMeshData = std::make_shared<MeshData>(std::move(meshData));
        OnMeshDataChanged();
    }

    void MeshComponent::SetSharedMeshData(Shared<const MeshData> meshData, bool hasDefaultIndices)
    {
        CORE_ASSERT(meshData != nullptr);
        // Another component made it as a MeshData, and EditMeshData copies it for as long as it is shared
        mMeshData = std::const_pointer_cast<MeshData>(std::move(meshData));
        mHasDefaultIndices = hasDefaultIndices;
        mDirty = true;
        UpdateBounds();
    }

    void MeshComponent::OnMeshDataChanged()
    {
        mHasDefaultIndices = mMeshData->Indices.empty();
        mMeshData->FillDefaultIndices();
        mDirty = true;
        UpdateBounds();
    }

    void MeshComponent::UpdateJointBoxes()
    {
        mJointBoxes.clear();
        const MeshData& mesh = *mMeshData;
        if (!mesh.HasJoints() || !mesh.IsValid())
        {
            return;
        }

        std::map<unsigned int, std::pair<glm::vec3, glm::vec3>> ranges; // Per joint: minimum, maximum
        for (size_t vertex = 0; vertex < mesh.Positions.size(); ++vertex)
        {
            const glm::vec3& position = mesh.Positions[vertex];
            for (int influence = 0; influence < 4; ++influence)
            {
                const float index = mesh.JointIndices[vertex][influence];
                if (!(mesh.JointWeights[vertex][influence] > 0.f) || !(index >= 0.f && index < 65536.f))
                {
                    continue;
                }
                const auto [range, isNew] = ranges.try_emplace(static_cast<unsigned int>(index), position, position);
                if (!isNew)
                {
                    range->second.first = glm::min(range->second.first, position);
                    range->second.second = glm::max(range->second.second, position);
                }
            }
        }
        mJointBoxes.reserve(ranges.size());
        for (const auto& [joint, range] : ranges)
        {
            mJointBoxes.push_back({joint, (range.first + range.second) * 0.5f, (range.second - range.first) * 0.5f});
        }
    }

    void MeshComponent::UpdateBounds()
    {
        UpdateJointBoxes();
        mBoundsCenter = glm::vec3(0.f);
        mBoundsHalfSize = glm::vec3(0.f);
        if (!mMeshData->Positions.empty())
        {
            glm::vec3 minimum = mMeshData->Positions.front();
            glm::vec3 maximum = minimum;
            for (const glm::vec3& position : mMeshData->Positions)
            {
                minimum = glm::min(minimum, position);
                maximum = glm::max(maximum, position);
            }
            mBoundsCenter = (minimum + maximum) * 0.5f;
            mBoundsHalfSize = (maximum - minimum) * 0.5f;
        }
    }

    bool MeshComponent::UploadToGPU(BaseResourceManager* resourceManager)
    {
        if (resourceManager == nullptr)
        {
            IP_ENGINE_ERROR("MeshComponent of entity {}: can't upload without a resource manager", GetOwner());
            return false;
        }

        if (!mMeshData->IsValid())
        {
            IP_ENGINE_WARN("MeshComponent of entity {}: invalid MeshData (no position, attribute count mismatch or index out of range), it won't be drawn", GetOwner());
            ReleaseGPUBuffers();
            mDirty = false; // Don't retry (and warn) every frame: the next edit marks it dirty again
            return false;
        }

        if (mVertexBuffer == nullptr)
        {
            mVertexBuffer.reset(resourceManager->CreateVertexBuffer());
        }
        if (mIndexBuffer == nullptr)
        {
            mIndexBuffer.reset(resourceManager->CreateIndexBuffer());
        }
        if (!IsUploaded())
        {
            IP_ENGINE_ERROR("MeshComponent of entity {}: failed to create the GPU buffers", GetOwner());
            ReleaseGPUBuffers();
            return false;
        }

        UploadMeshAttribute(mVertexBuffer.get(), MESH_POSITION_LOCATION, mMeshData->Positions, 3);
        UploadMeshAttribute(mVertexBuffer.get(), MESH_NORMAL_LOCATION, mMeshData->Normals, 3);
        UploadMeshAttribute(mVertexBuffer.get(), MESH_TEXTURE_COORDINATE_LOCATION, mMeshData->TextureCoordinates, 2);
        UploadMeshAttribute(mVertexBuffer.get(), MESH_COLOR_LOCATION, mMeshData->Colors, 4);
        UploadMeshAttribute(mVertexBuffer.get(), MESH_TANGENT_LOCATION, mMeshData->Tangents, 4);
        UploadMeshAttribute(mVertexBuffer.get(), MESH_JOINT_INDICES_LOCATION, mMeshData->JointIndices, 4);
        UploadMeshAttribute(mVertexBuffer.get(), MESH_JOINT_WEIGHTS_LOCATION, mMeshData->JointWeights, 4);

        mIndexBuffer->SetData(
            mMeshData->Indices.data(), static_cast<unsigned int>(mMeshData->Indices.size() * sizeof(unsigned int))
        );

        mDirty = false;
        return true;
    }

    void MeshComponent::ReleaseGPUBuffers()
    {
        mVertexBuffer.reset();
        mIndexBuffer.reset();
        mDirty = true;
    }
}
