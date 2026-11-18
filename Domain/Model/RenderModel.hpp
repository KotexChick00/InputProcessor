#pragma once
#include <vector>
#include <Systems/Renderer/IRendererSystem.hpp>
#include <Model/Mesh.hpp>

namespace Model {
	class RenderModel {
	public:
		explicit RenderModel(std::vector<Mesh> meshes);
		~RenderModel();
		const std::vector<Mesh>& GetMeshes() const { return mMeshes; }

		void Render(CoreEngine::IRendererSystem* renderer, CoreEngine::IShader* shader);

	private:
		struct SubMesh {
			unsigned int IndexCount = 0;
			unsigned int StartIndexByteOffset = 0;
			IMaterial* Material = nullptr;
	
		};

		void UploadToGPU(CoreEngine::BaseResourceManager* resourceManager);

	private:
		std::vector<Mesh> mMeshes;
		std::vector<SubMesh> mSubMeshes;
		CoreEngine::IVertexBuffer* mVertexBuffer = nullptr;
		CoreEngine::IIndexBuffer* mIndexBuffer = nullptr;
	};
}
