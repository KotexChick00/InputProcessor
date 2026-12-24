#pragma once
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <Model/ImportedScene.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>

#include <string>
#include <vector>

namespace Model {
	class AssimpMaterialReader;
	class AssimpSkinReader;

	// Đọc file model bằng Assimp thành ImportedScene (cây node, mesh dạng MeshData, vật liệu Phong, đèn, camera, animation, skin).
	// Không đọc: morph target, điểm và đường, map độ trong suốt, gồ ghề và phát sáng. Những gì bị bỏ mà người dùng cần biết nằm trong
	// ImportedScene::Warnings.
	// Khác AssimpModelImporter (bake transform vào đỉnh, trả RenderModel), importer này giữ nguyên cây node.
	class AssimpSceneImporter : public ISceneImporter {
	public:
		// resourceManager tạo texture của vật liệu; nullptr thì bỏ qua texture.
		explicit AssimpSceneImporter(CoreEngine::BaseResourceManager* resourceManager);
		std::unique_ptr<ImportedScene> ImportScene(const char* file, size_t maxEntities) override;
		~AssimpSceneImporter() override = default;

	private:
		void ProcessNode(
			const aiNode* node,
			int parent,
			const aiScene* scene,
			AssimpMaterialReader& materials,
			AssimpSkinReader& skins
		);
		// false nếu mesh không có tam giác nào (chỉ có điểm/đường, đám mây điểm, mesh rỗng): không có gì để vẽ.
		// skins: nullptr thì không đọc skin của mesh.
		bool ProcessMesh(
			const aiMesh* mesh,
			const aiMatrix4x4& transform,
			AssimpMaterialReader& materials,
			AssimpSkinReader* skins,
			ImportedMesh& result
		);
		void Flatten(const aiScene* scene, AssimpMaterialReader& materials);
		// Cảnh báo về những phần của cả file mà importer này không đọc.
		void ReportSkippedParts(const aiScene* scene);

	private:
		CoreEngine::BaseResourceManager* mResourceManager;
		std::unique_ptr<ImportedScene> mResult; // của lần đọc này
	};
}
