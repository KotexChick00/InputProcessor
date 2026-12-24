#pragma once
#include <assimp/scene.h>
#include <Model/ImportedScene.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>

#include <map>
#include <optional>
#include <string>
#include <tuple>

namespace Model {
	// Vật liệu là metallic-roughness, đọc thành ImportedPbr: file có hệ số metallic, map metalness hoặc map roughness (kể
	// cả "specularRoughness" của Maya). Chỉ hệ số roughness thì không tính, vì Assimp tự suy nó từ ShininessExponent của
	// FBX. isFbx: map ReflectionFactor của FBX, mà Assimp xếp vào ô metalness, không tính.
	bool IsMetallicRoughness(const aiMaterial& material, bool isFbx);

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
		// Một map của vật liệu, chưa nạp.
		struct Map {
			std::string Path; // ảnh nhúng: tên mà vật liệu ghi; file ngoài: đường dẫn đã tìm
			const aiTexture* Embedded = nullptr; // nullptr khi là file ngoài
			CoreEngine::TextureConfiguration Sampler;
		};
		// Ảnh ghép từ hai map, và map nào đọc được.
		struct PackedImage {
			CoreEngine::ITexture* Texture = nullptr;
			bool HasMetallic = false;
			bool HasRoughness = false;
		};

		ImportedPhong ReadPhong(const aiMesh& mesh);
		ImportedPbr ReadPbr(const aiMesh& mesh);
		// Đặt MetallicRoughnessTexture, và 1 vào hệ số mà một map thay.
		void ReadMetallicRoughness(const aiMesh& mesh, ImportedPbr& pbr);
		// Map emissive nằm ở ô EMISSIVE, vật liệu PBR của Maya và 3ds Max thì ở EMISSION_COLOR. nullptr khi bị tắt.
		CoreEngine::ITexture* LoadEmissiveTexture(const aiMesh& mesh, CoreEngine::TextureColorSpace colorSpace);
		// nullopt khi vật liệu không có map này, hoặc không nạp được nó (đã cảnh báo).
		std::optional<Map> FindMap(const aiMesh& mesh, aiTextureType type);
		CoreEngine::ITexture* LoadMap(const aiMesh& mesh, const Map& map, CoreEngine::TextureColorSpace colorSpace);
		CoreEngine::ITexture* LoadTexture(
			const aiMesh& mesh, aiTextureType type, CoreEngine::TextureColorSpace colorSpace
		);
		// Ghép hai map thành một ảnh nhúng. nullopt: vật liệu không có map đó (ít nhất một map có).
		PackedImage PackMaps(
			const aiMesh& mesh, const std::optional<Map>& metallic, const std::optional<Map>& roughness
		);
		void WarnUnreadable(const aiMesh& mesh, const std::string& path);
		// Ghi nguồn của một texture đang dùng vào ImportedScene::Textures (mỗi texture một lần). embedded: nullptr khi là file ngoài.
		void RecordTexture(
			CoreEngine::ITexture* texture,
			const std::string& source,
			const aiTexture* embedded,
			const CoreEngine::TextureConfiguration& sampler
		);
		// Cảnh báo về những map làm hình vẽ khác hẳn mà vật liệu không có chỗ chứa.
		void ReportSkippedMaps(const aiMaterial* material, bool isPbr);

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
		// Ảnh ghép đã tạo, theo đường dẫn hai map (rỗng: không có) và cách lấy mẫu: nhiều mesh dùng chung một vật liệu.
		std::map<std::tuple<std::string, std::string, CoreEngine::TextureConfiguration>, PackedImage> mPackedImages;
	};
}
