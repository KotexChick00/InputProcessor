#pragma once
#include <Model/ImportedScene.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>

#include <memory>

namespace Model {
	// Đọc PLY thành một node với một mesh Phong. Màu lấy từ đỉnh, hoặc từ mặt khi đỉnh không có màu. File không có mặt nào
	// (đám mây điểm) thành node không có mesh. "comment TextureFile" là texture màu nền. Header của PlySceneExporter cho
	// biết đơn vị và trục; file của chương trình khác không bị đổi.
	class PlySceneImporter : public ISceneImporter {
	public:
		// resources tạo texture; nullptr thì bỏ qua texture.
		explicit PlySceneImporter(CoreEngine::BaseResourceManager* resources = nullptr)
			: mResources(resources) {}

		// nullptr, có log, khi file hỏng. file là UTF-8. Kết quả chỉ có một node nên maxEntities không đổi gì.
		std::unique_ptr<ImportedScene> ImportScene(const char* file, size_t maxEntities) override;

	private:
		CoreEngine::BaseResourceManager* mResources;
	};
}
