#pragma once
#include <Model/Formats/MeshExportOptions.hpp>
#include <Model/ISceneExporter.hpp>

namespace Model {
	// Ghi ImportedScene ra file PLY binary. PLY giữ hình khối, normal, UV và màu đỉnh: mọi mesh đang hiện được gộp lại theo
	// toạ độ cảnh, mesh có skin ở tư thế các khớp hiện tại. Màu nền của vật liệu được nhân vào màu đỉnh.
	class PlySceneExporter : public ISceneExporter {
	public:
		explicit PlySceneExporter(MeshExportOptions options = {})
			: mOptions(options) {}

		// false khi không có mesh đang hiện, một đỉnh không hữu hạn, hoặc không ghi được file.
		bool ExportScene(const ImportedScene& scene, const char* file) override;
		bool HoldsScene() const override { return false; }
		std::vector<std::string> FindDropped(const ImportedScene& scene) const override;

	private:
		MeshExportOptions mOptions;
	};
}
