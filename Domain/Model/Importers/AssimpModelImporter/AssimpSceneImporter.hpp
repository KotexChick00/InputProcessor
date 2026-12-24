#pragma once
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <Model/ImportedScene.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>

#include <map>
#include <string>
#include <utility>
#include <vector>

namespace Model {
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
			const aiNode* node, int parent, const aiScene* scene, const std::string& directory, AssimpSkinReader& skins
		);
		// false nếu mesh không có tam giác nào (chỉ có điểm/đường, đám mây điểm, mesh rỗng): không có gì để vẽ.
		// skins: nullptr thì không đọc skin của mesh.
		bool ProcessMesh(
			const aiMesh* mesh,
			const aiMatrix4x4& transform,
			const aiScene* scene,
			const std::string& directory,
			AssimpSkinReader* skins,
			ImportedMesh& result
		);
		// Vật liệu của mesh.
		ImportedMaterial ProcessMaterial(const aiMesh* mesh, const aiScene* scene, const std::string& directory);
		CoreEngine::ITexture* LoadTexture(
			const aiMesh* mesh, aiTextureType type, const aiScene* scene, const std::string& directory
		);
		// Ghi nguồn của một texture đang dùng vào ImportedScene::Textures (mỗi texture một lần). embedded: nullptr khi là file ngoài.
		void RecordTexture(CoreEngine::ITexture* texture, const std::string& source, const aiTexture* embedded, const CoreEngine::TextureConfiguration& sampler);
		void Flatten(const aiScene* scene, const std::string& directory);
		// Cảnh báo về những phần của cả file mà importer này không đọc.
		void ReportSkippedParts(const aiScene* scene);
		// Cảnh báo về những map làm hình vẽ khác hẳn mà vật liệu Phong không có chỗ chứa.
		void ReportSkippedMaps(const aiMaterial* material);

	private:
		CoreEngine::BaseResourceManager* mResourceManager;
		// Texture của các ảnh nhúng trong lần đọc này. Cách lấy mẫu thuộc về texture chứ không thuộc ảnh: một ảnh dùng với hai
		// cách cần hai texture. Ảnh ngoài không cần nhớ: CreateTexture đã dùng chung.
		std::map<std::pair<const aiTexture*, CoreEngine::TextureConfiguration>, CoreEngine::ITexture*>
			mEmbeddedTextures;
		std::unique_ptr<ImportedScene> mResult; // của lần đọc này
	};
}
