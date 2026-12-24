#pragma once
#include <pch.h>
#include <ECS/IComponent.hpp>
#include <Systems/Renderer/Components/MeshData.hpp>
#include <Systems/Renderer/Resource/IVertexBuffer.hpp>
#include <Systems/Renderer/Resource/IIndexBuffer.hpp>

namespace CoreEngine
{
    class BaseResourceManager;

    // Around the vertices of a skinned mesh that follow one joint (with a weight above 0), in the mesh's own space.
    struct JointBox
    {
        unsigned int Joint = 0;
        glm::vec3 Center = glm::vec3(0.f);
        glm::vec3 HalfSize = glm::vec3(0.f);
    };

    // Geometry of an entity: the MeshData (CPU side) and the VertexBuffer/IndexBuffer it is uploaded to.
    // A render system calls UploadToGPU() when IsDirty(), then binds GetVertexBuffer() and GetIndexBuffer()
    // and draws GetIndexCount() indices.
    // When the MeshData is given without Indices, they are filled with 0, 1, ..., Positions.size() - 1
    // and kept in sync with the vertex count on every edit.
    // The shader it is drawn with lives in the MeshMaterialComponent of the same entity.
    // The component owns its buffers: destroy it (DestroyActor / ECS::Shutdown) or call ReleaseGPUBuffers()
    // while the renderer and its GL context are still alive.
    class CORE_API MeshComponent : public ECS::IComponent
    {
    public:
        MeshComponent() = default;
        explicit MeshComponent(MeshData meshData);
        ~MeshComponent() override;

        MeshComponent(const MeshComponent&) = delete;
        MeshComponent& operator=(const MeshComponent&) = delete;

        CORE_FORCE_INLINE const MeshData& GetMeshData() const { return *mMeshData; }
        CORE_FORCE_INLINE size_t GetVertexCount() const { return mMeshData->GetVertexCount(); }
        CORE_FORCE_INLINE size_t GetIndexCount() const { return mMeshData->GetIndexCount(); }
        CORE_FORCE_INLINE bool HasDefaultIndices() const { return mHasDefaultIndices; }

        void SetMeshData(MeshData meshData);

        // The data itself, not a copy: whoever holds it keeps it as it is now, because the next edit of this component
        // copies it first. For keeping a mesh (the Editor's Undo) without its vertices taking memory twice.
        CORE_FORCE_INLINE Shared<const MeshData> ShareMeshData() const { return mMeshData; }
        // Uses data that came from ShareMeshData, with the HasDefaultIndices() the mesh had then.
        void SetSharedMeshData(Shared<const MeshData> meshData, bool hasDefaultIndices);

        // Edits the data in place (in a copy when it is shared): edit(MeshData&). Marks the mesh dirty, and regenerates the
        // default indices if the edit left them empty or they were default before the edit.
        template <typename TEdit>
        void EditMeshData(TEdit&& edit)
        {
            if (mMeshData.use_count() > 1)
            {
                mMeshData = std::make_shared<MeshData>(*mMeshData);
            }
            if (mHasDefaultIndices)
            {
                mMeshData->Indices.clear();
            }

            std::forward<TEdit>(edit)(*mMeshData);
            OnMeshDataChanged();
        }

        // Creates the buffers on the first call, then (re)uploads every attribute and the indices.
        // Empty attributes are disabled. If the MeshData is invalid it logs once, releases the buffers and
        // returns false: the mesh isn't drawn until its data is changed again.
        bool UploadToGPU(BaseResourceManager* resourceManager);
        // Deletes the buffers; the next UploadToGPU() creates them again.
        void ReleaseGPUBuffers();

        // Null until the first successful UploadToGPU().
        CORE_FORCE_INLINE IVertexBuffer* GetVertexBuffer() const { return mVertexBuffer.get(); }
        CORE_FORCE_INLINE IIndexBuffer* GetIndexBuffer() const { return mIndexBuffer.get(); }
        CORE_FORCE_INLINE bool IsUploaded() const { return mVertexBuffer != nullptr && mIndexBuffer != nullptr; }

        // True when the MeshData changed since the last upload (or was never uploaded).
        CORE_FORCE_INLINE bool IsDirty() const { return mDirty; }

        // Center of the positions' bounding box, in the mesh's own space (updated on every change).
        // The renderer sorts the transparent meshes by it.
        CORE_FORCE_INLINE const glm::vec3& GetBoundsCenter() const { return mBoundsCenter; }
        // Half the size of that box. The ShadowRenderer skips the meshes outside a shadow map by it.
        CORE_FORCE_INLINE const glm::vec3& GetBoundsHalfSize() const { return mBoundsHalfSize; }
        // One per joint a vertex follows, none for a mesh without joint arrays (updated on every change). SkinPose gets the
        // bounds of the posed mesh from them.
        CORE_FORCE_INLINE const std::vector<JointBox>& GetJointBoxes() const { return mJointBoxes; }

    private:
        void OnMeshDataChanged();
        void UpdateBounds();
        void UpdateJointBoxes();

    private:
        Shared<MeshData> mMeshData = std::make_shared<MeshData>(); // Only changed while nobody else has it
        Unique<IVertexBuffer> mVertexBuffer = nullptr;
        Unique<IIndexBuffer> mIndexBuffer = nullptr;
        bool mHasDefaultIndices = true;
        bool mDirty = true; // A new mesh has never been uploaded
        glm::vec3 mBoundsCenter = glm::vec3(0.f);
        glm::vec3 mBoundsHalfSize = glm::vec3(0.f);
        std::vector<JointBox> mJointBoxes;
    };
}
