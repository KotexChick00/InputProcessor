#pragma once
#include <pch.h>
#include <ECS/IComponent.hpp>
#include <Systems/Renderer/Components/MeshData.hpp>
#include <Systems/Renderer/Resource/IVertexBuffer.hpp>
#include <Systems/Renderer/Resource/IIndexBuffer.hpp>
#include <Systems/Renderer/Resource/IShader.hpp>

namespace CoreEngine
{
    class BaseResourceManager;

    // Geometry of an entity: the MeshData (CPU side) and the VertexBuffer/IndexBuffer it is uploaded to.
    // A render system calls UploadToGPU() when IsDirty(), then binds GetVertexBuffer() and GetIndexBuffer()
    // and draws GetIndexCount() indices.
    // When the MeshData is given without Indices, they are filled with 0, 1, ..., Positions.size() - 1
    // and kept in sync with the vertex count on every edit.
    // The component owns its buffers: destroy it (DestroyActor / ECS::Shutdown) or call ReleaseGPUBuffers()
    // while the renderer and its GL context are still alive.
    class CORE_API MeshComponent : public ECS::IComponent
    {
    public:
        MeshComponent() = default;
        explicit MeshComponent(MeshData meshData, IShader* shader = nullptr);
        ~MeshComponent() override;

        MeshComponent(const MeshComponent&) = delete;
        MeshComponent& operator=(const MeshComponent&) = delete;

        CORE_FORCE_INLINE const MeshData& GetMeshData() const { return mMeshData; }
        CORE_FORCE_INLINE size_t GetVertexCount() const { return mMeshData.GetVertexCount(); }
        CORE_FORCE_INLINE size_t GetIndexCount() const { return mMeshData.GetIndexCount(); }
        CORE_FORCE_INLINE bool HasDefaultIndices() const { return mHasDefaultIndices; }

        void SetMeshData(MeshData meshData);

        // Edits the data in place: edit(MeshData&). Marks the mesh dirty, and regenerates the
        // default indices if the edit left them empty or they were default before the edit.
        template <typename TEdit>
        void EditMeshData(TEdit&& edit)
        {
            if (mHasDefaultIndices)
            {
                mMeshData.Indices.clear();
            }

            std::forward<TEdit>(edit)(mMeshData);
            OnMeshDataChanged();
        }

        // Creates the buffers on the first call, then (re)uploads every attribute and the indices.
        // Empty attributes are disabled. If the MeshData is invalid it logs once, releases the buffers and
        // returns false: the mesh isn't drawn until its data is changed again.
        bool UploadToGPU(BaseResourceManager* resourceManager);
        // Deletes the buffers; the next UploadToGPU() creates them again.
        void ReleaseGPUBuffers();

        // Shader the mesh is drawn with. Null: the renderer's default shader (positions as they are,
        // vertex colors). The shader is borrowed: it belongs to the resource manager and may be shared.
        CORE_FORCE_INLINE IShader* GetShader() const { return mShader; }
        CORE_FORCE_INLINE void SetShader(IShader* shader) { mShader = shader; }

        // Null until the first successful UploadToGPU().
        CORE_FORCE_INLINE IVertexBuffer* GetVertexBuffer() const { return mVertexBuffer.get(); }
        CORE_FORCE_INLINE IIndexBuffer* GetIndexBuffer() const { return mIndexBuffer.get(); }
        CORE_FORCE_INLINE bool IsUploaded() const { return mVertexBuffer != nullptr && mIndexBuffer != nullptr; }

        // True when the MeshData changed since the last upload (or was never uploaded).
        CORE_FORCE_INLINE bool IsDirty() const { return mDirty; }

    private:
        void OnMeshDataChanged();

    private:
        MeshData mMeshData;
        Unique<IVertexBuffer> mVertexBuffer = nullptr;
        Unique<IIndexBuffer> mIndexBuffer = nullptr;
        IShader* mShader = nullptr; // Borrowed, owned by the resource manager
        bool mHasDefaultIndices = true;
        bool mDirty = true; // A new mesh has never been uploaded
    };
}
