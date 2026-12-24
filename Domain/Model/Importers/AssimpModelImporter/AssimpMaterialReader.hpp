#pragma once
#include <assimp/scene.h>
#include <Model/ImportedScene.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>

#include <map>
#include <string>
#include <tuple>

namespace Model {
	// Đọc vật liệu và texture của các mesh Assimp trong một scene. Mỗi lần đọc file dùng một reader.
	class AssimpMaterialReader {
	public:
		// resources tạo texture của vật liệu; nullptr thì bỏ qua texture. directory: thư mục chứa file model, UTF-8.
		// resources, scene và result phải sống lâu hơn reader này.
		AssimpMaterialReader(
			CoreEngine::BaseResourceManager* resources,
			const aiScene& scene,
			std::string directory,
			ImportedScene& result
		);
		// Vật liệu của mesh.
		ImportedMaterial Read(const aiMesh& mesh);

	private:
		CoreEngine::ITexture* LoadTexture(
			const aiMesh& mesh, aiTextureType type, CoreEngine::TextureColorSpace colorSpace
		);
		// Ghi nguồn của một texture đang dùng vào ImportedScene::Textures (mỗi texture một lần). embedded: nullptr khi là file ngoài.
		void RecordTexture(
			CoreEngine::ITexture* texture,
			const std::string& source,
			const aiTexture* embedded,
			const CoreEngine::TextureConfiguration& sampler
		);
		// Cảnh báo về những map làm hình vẽ khác hẳn mà vật liệu Phong không có chỗ chứa.
		void ReportSkippedMaps(const aiMaterial* material);

	private:
		CoreEngine::BaseResourceManager* mResources;
		const aiScene& mScene;
		std::string mDirectory;
		ImportedScene& mResult;
		// Texture của các ảnh nhúng trong lần đọc này. Cách lấy mẫu và không gian màu thuộc về texture chứ không thuộc ảnh:
		// một ảnh dùng với hai cách cần hai texture. Ảnh ngoài không cần nhớ: CreateTexture đã dùng chung.
		std::map<
			std::tuple<const aiTexture*, CoreEngine::TextureConfiguration, CoreEngine::TextureColorSpace>,
			CoreEngine::ITexture*>
			mEmbeddedTextures;
	};
}
