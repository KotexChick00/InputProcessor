#pragma once
#include <Model/ISceneExporter.hpp>

namespace Model {
	// Ghi ImportedScene ra file OBJ, file MTL cùng tên và thư mục ảnh "<tên>_textures". Mọi mesh đang hiện được đưa về tọa
	// độ cảnh (mét, Y lên), mesh có skin ở tư thế các khớp; mỗi node một "o", vật liệu giống nhau ghi một lần.
	class ObjSceneExporter : public ISceneExporter {
	public:
		// false khi không có mesh đang hiện, một đỉnh hay giá trị vật liệu không hữu hạn, ảnh của một texture không đọc được,
		// hoặc không ghi được file.
		bool ExportScene(const ImportedScene& scene, const char* file) override;
		bool HoldsScene() const override { return false; }
		std::vector<std::string> GetCompanionNames(const char* file) const override;
		std::vector<std::string> FindDropped(const ImportedScene& scene) const override;
	};
}
