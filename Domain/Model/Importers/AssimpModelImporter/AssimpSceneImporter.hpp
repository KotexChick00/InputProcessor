#pragma once
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <Model/ImportedScene.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>

#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace Model {
	// Đọc file model bằng Assimp thành ImportedScene (cây node, mesh dạng MeshData, vật liệu Phong, đèn).
	// Không đọc: animation, camera, skin, morph target, điểm và đường. Những gì bị bỏ mà người dùng cần biết nằm trong
	// ImportedScene::Warnings.
	// Khác AssimpModelImporter (bake transform vào đỉnh, trả RenderModel), importer này giữ nguyên cây node.
	class AssimpSceneImporter : public ISceneImporter {
	public:
		// resourceManager tạo texture của vật liệu; nullptr thì bỏ qua texture.
		explicit AssimpSceneImporter(CoreEngine::BaseResourceManager* resourceManager);
		std::unique_ptr<ImportedScene> ImportScene(const char* file, size_t maxEntities) override;
		~AssimpSceneImporter() override = default;

	private:
		void ProcessNode(const aiNode* node, int parent, const aiScene* scene, const std::string& directory);
		// false nếu mesh không có tam giác nào (chỉ có điểm/đường, đám mây điểm, mesh rỗng): không có gì để vẽ.
		bool ProcessMesh(const aiMesh* mesh, const aiMatrix4x4& transform, const aiScene* scene, const std::string& directory, ImportedMesh& result);
		ImportedMaterial ProcessMaterial(const aiMaterial* material, const aiScene* scene, const std::string& directory);
		// source: nguồn của texture trả về (file đã tìm được, hoặc tên ảnh nhúng), rỗng khi không có texture.
		CoreEngine::ITexture* LoadTexture(const aiMaterial* material, aiTextureType type, const aiScene* scene, const std::string& directory, std::string& source);
		// Ghi nguồn của một texture đang dùng vào ImportedScene::Textures (mỗi texture một lần). embedded: nullptr khi là file ngoài.
		void RecordTexture(CoreEngine::ITexture* texture, const std::string& source, const aiTexture* embedded, const CoreEngine::TextureConfiguration& sampler);
		void Flatten(const aiScene* scene, const std::string& directory);
		// Cảnh báo về những phần của cả file mà importer này không đọc.
		void ReportSkippedParts(const aiScene* scene);

	private:
		CoreEngine::BaseResourceManager* mResourceManager;
		// Texture tạo từ bộ nhớ trong lần đọc này: ảnh nhúng, và ảnh ngoài (theo đường dẫn) có wrap khác Repeat.
		// Wrap thuộc về texture chứ không thuộc ảnh: một ảnh dùng với hai cách wrap cần hai texture.
		using TextureKey = std::tuple<const aiTexture*, std::string, CoreEngine::WrapMethod, CoreEngine::WrapMethod>;
		std::map<TextureKey, CoreEngine::ITexture*> mSampledTextures;
		std::unique_ptr<ImportedScene> mResult; // của lần đọc này
	};
}
