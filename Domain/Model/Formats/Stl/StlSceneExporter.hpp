#pragma once
#include <Model/ISceneExporter.hpp>

namespace Model {
	enum class StlLengthUnit {
		Meter,
		Millimeter
	};

	// Trục hướng lên của file.
	enum class StlUpAxis {
		Y,
		Z
	};

	// Mặc định hợp với phần mềm in 3D.
	struct StlExportOptions {
		StlLengthUnit Unit = StlLengthUnit::Millimeter;
		StlUpAxis Up = StlUpAxis::Z;
	};

	// Ghi ImportedScene ra file STL binary. STL chỉ có tam giác: mọi mesh đang hiện được gộp lại theo toạ độ cảnh, mesh có
	// skin ở tư thế các khớp hiện tại. Facet normal tính từ ba đỉnh sau biến đổi.
	class StlSceneExporter : public ISceneExporter {
	public:
		explicit StlSceneExporter(StlExportOptions options = {})
			: mOptions(options) {}

		// false khi không có mesh đang hiện, một đỉnh không hữu hạn, hoặc không ghi được file.
		bool ExportScene(const ImportedScene& scene, const char* file) override;
		bool HoldsScene() const override { return false; }
		std::vector<std::string> FindDropped(const ImportedScene& scene) const override;

	private:
		StlExportOptions mOptions;
	};
}
