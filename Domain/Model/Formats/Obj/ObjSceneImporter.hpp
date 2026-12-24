#pragma once
#include <Model/ImportedScene.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>

#include <memory>

namespace Model {
	// Đọc OBJ thành cây node. Mỗi "o" là một node con của node gốc mang tên file; file không có "o" thì mỗi "g". Trong một
	// node, mỗi vật liệu là một mesh mang tên vật liệu.
	class ObjSceneImporter : public ISceneImporter {
	public:
		// resources tạo texture; nullptr thì bỏ qua texture.
		explicit ObjSceneImporter(CoreEngine::BaseResourceManager* resources = nullptr)
			: mResources(resources) {}

		// nullptr, có log, khi file hỏng. file là UTF-8. Cảnh cần nhiều entity hơn maxEntities được gộp thành một node.
		std::unique_ptr<ImportedScene> ImportScene(const char* file, size_t maxEntities) override;

	private:
		CoreEngine::BaseResourceManager* mResources;
	};
}
