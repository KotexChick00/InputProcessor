#pragma once
#include <Model/Formats/Obj/ObjDocument.hpp>
#include <Model/ImportedScene.hpp>

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace CoreEngine {
	class BaseResourceManager;
}

namespace Model {
	// Đổi các dòng mtllib và usemtl thành ImportedMaterial. Mỗi thư viện, vật liệu và ảnh chỉ đọc một lần; file hỏng có
	// thể nêu rất nhiều tên, nên mọi thứ được tìm bằng bảng tra.
	class ObjMaterialBuilder {
	public:
		// directory, stem: thư mục và tên (không đuôi, UTF-8) của file OBJ. Textures được ghi vào result.
		ObjMaterialBuilder(
			const ObjDocument& document,
			std::filesystem::path directory,
			const std::string& stem,
			CoreEngine::BaseResourceManager* resources,
			ImportedScene& result
		);

		// index: chỉ số trong ObjDocument::Materials.
		const ImportedMaterial& Get(std::uint32_t index);

		// Gọi sau cùng: ImportedScene::Warn tìm lần lượt, nên danh sách dài này chỉ được nối vào khi đã đọc xong.
		void AppendWarnings();

	private:
		struct Map {
			std::string Path; // UTF-8
			CoreEngine::TextureConfiguration Sampler;
			float BumpScale = 1.0f;
		};

		void Warn(std::string message);
		void WarnUnreadable(const std::string& material, const std::string& path);
		void ReadLibraries(const std::string& stem);
		// Phần còn lại của dòng mtllib là một tên file (được có dấu cách), hoặc nhiều tên cách nhau.
		std::vector<std::string> LibraryNames(const std::string& line) const;
		// false khi không có file, hoặc không đọc được.
		bool ReadLibrary(const std::string& name);
		ImportedMaterial Build(const std::string& usedName);
		// Cùng luật với AssimpMaterialReader::ReadHighlight: chỉ thay mặc định khi file có cả Ks và Ns.
		void ReadHighlight(
			const ObjMaterial& source,
			const std::filesystem::path& folder,
			const std::string& name,
			ImportedPhong& phong
		);
		// "norm", "map_Kn" là normal map. "bump" theo đặc tả MTL là độ cao, nhưng Blender ghi normal map vào đó: ảnh có
		// màu là normal map, ảnh xám thì không.
		void ReadNormalMap(
			const ObjMaterial& source,
			const std::filesystem::path& folder,
			const std::string& name,
			ImportedMaterial& result
		);
		// Map thay cho hệ số của file.
		void ReadMetallicRoughness(
			const ObjMaterial& source, const std::filesystem::path& folder, const std::string& name, ImportedPbr& pbr
		);
		struct PackedImage {
			CoreEngine::ITexture* Texture = nullptr;
			std::string Label; // rỗng: không ghép được
			bool IsMetallicUnreadable = false;
			bool IsRoughnessUnreadable = false;
		};

		// Ghép một lần cho mỗi cặp ảnh và cách lấy mẫu; cảnh báo là việc của người gọi, cho từng vật liệu. metallic,
		// roughness: có ít nhất một.
		const PackedImage& Pack(const std::optional<Map>& metallic, const std::optional<Map>& roughness);
		// Rỗng khi file không nêu map, hoặc không có resource manager. folder: thư mục của file MTL.
		std::optional<Map> Find(const std::optional<ObjTexture>& texture, const std::filesystem::path& folder) const;
		CoreEngine::ITexture* Load(
			const std::optional<Map>& map, CoreEngine::TextureColorSpace colorSpace, const std::string& material
		);
		void Record(
			CoreEngine::ITexture* texture,
			const std::string& source,
			std::shared_ptr<const std::vector<unsigned char>> bytes,
			const CoreEngine::TextureConfiguration& sampler
		);
		// Nội dung file ảnh; rỗng khi không đọc được.
		const std::vector<unsigned char>& Bytes(const std::string& path);
		std::optional<bool> IsGray(const std::string& path);

		const ObjDocument& mDocument;
		std::filesystem::path mDirectory;
		CoreEngine::BaseResourceManager* mResources;
		ImportedScene& mResult;

		std::vector<ObjMaterial> mLibrary;
		std::vector<std::filesystem::path> mFolders; // thư mục của file MTL của từng vật liệu trong mLibrary
		std::unordered_map<std::string_view, size_t> mByName; // tên -> chỉ số trong mLibrary
		std::unordered_set<std::string> mReadFiles;
		std::vector<std::optional<ImportedMaterial>> mMaterials; // theo chỉ số trong ObjDocument::Materials

		std::map<
			std::tuple<std::string, CoreEngine::TextureColorSpace, CoreEngine::TextureConfiguration>,
			CoreEngine::ITexture*>
			mLoaded;
		// Ảnh ghép, theo đường dẫn hai map (rỗng: không có) và cách lấy mẫu.
		std::map<std::tuple<std::string, std::string, CoreEngine::TextureConfiguration>, PackedImage> mPacked;
		size_t mPackedCount = 0; // số ảnh ghép đã tạo
		std::unordered_set<const CoreEngine::ITexture*> mRecorded;
		std::unordered_map<std::string, std::vector<unsigned char>> mBytes;
		std::unordered_map<std::string, std::optional<bool>> mIsGray;

		// MtlReader giới hạn số câu của danh sách nó nhận, nên nó có danh sách riêng.
		std::vector<std::string> mLibraryWarnings;
		std::vector<std::string> mWarnings;
		std::unordered_set<std::string> mWarned;
	};
}
