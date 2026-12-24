#pragma once
#include <Model/ImportedScene.hpp>

#include <memory>

namespace Model {
	// Đọc file .stl (ASCII hoặc binary) thành ImportedScene, đơn vị mét.
	//
	// Một solid thành một node, nhiều solid thành một node gốc và một node con cho mỗi solid. Mỗi tam giác giữ 3 đỉnh riêng.
	// Màu theo tam giác (VisCAM/SolidView, Materialise) thành vertex color. File do StlSceneExporter ghi được đổi lại về mét
	// và trục Y lên theo header của nó; file khác giữ nguyên số trong file.
	class StlSceneImporter : public ISceneImporter {
	public:
		std::unique_ptr<ImportedScene> ImportScene(const char* file, size_t maxEntities) override;
	};
}
