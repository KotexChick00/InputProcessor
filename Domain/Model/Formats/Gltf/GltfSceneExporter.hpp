#pragma once
#include <Model/ISceneExporter.hpp>

namespace Model {
	// Ghi ImportedScene ra glTF 2.0. Đuôi .glb: một file chứa tất cả. Đuôi khác: <tên>.gltf, <tên>.bin và các ảnh trong
	// <tên>_textures/.
	//
	// Phong không có trong glTF: roughness được tính gần đúng từ Shininess cho chương trình khác, còn giá trị đúng nằm trong
	// extras.InputProcessor để GltfSceneImporter đọc lại.
	class GltfSceneExporter : public ISceneExporter {
	public:
		bool ExportScene(const ImportedScene& scene, const char* file) override;
		std::vector<std::string> GetCompanionNames(const char* file) const override;
	};
}
