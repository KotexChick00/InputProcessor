#pragma once
#include <Model/Gltf/GltfDocument.hpp>
#include <Model/ImportedScene.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>

#include <filesystem>
#include <memory>
#include <utility>

namespace Model {
	// Đọc file .gltf và .glb (glTF 2.0) thành ImportedScene.
	//
	// Không đọc: skin, morph target, điểm và đường, metallic-roughness, occlusion, emissive. Những gì bị bỏ mà
	// người dùng cần biết nằm trong ImportedScene::Warnings.
	class GltfSceneImporter : public ISceneImporter {
	public:
		// resourceManager tạo texture của vật liệu; nullptr thì bỏ qua texture. chooseScene chỉ được gọi khi file có nhiều
		// scene; không có nó thì đọc scene mặc định của file.
		explicit GltfSceneImporter(CoreEngine::BaseResourceManager* resourceManager, SceneChooser chooseScene = {})
			: mResourceManager(resourceManager)
			, mChooseScene(std::move(chooseScene)) {}

		std::unique_ptr<ImportedScene> ImportScene(const char* file, size_t maxEntities) override;
		// Phần sau khi đã đọc file. directory: nơi tìm các file ảnh. Ném GltfError khi document không dùng được.
		std::unique_ptr<ImportedScene> ImportDocument(const GltfDocument& document, const std::filesystem::path& directory, size_t maxEntities);

	private:
		CoreEngine::BaseResourceManager* mResourceManager; // mượn
		SceneChooser mChooseScene;
	};
}
