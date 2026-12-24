#pragma once
#include <Model/ImportedScene.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>

#include <memory>
#include <string>

namespace Model {
	enum class SceneImporterSpec {
		Gltf,   // GltfSceneImporter: .gltf, .glb
		Stl,    // StlSceneImporter: .stl
		Ply,    // PlySceneImporter: .ply
		Obj,    // ObjSceneImporter: .obj
		Assimp, // AssimpSceneImporter (Model/Fallback/Assimp): fallback cho định dạng engine không tự đọc
	};

	class SceneImporterFactory {
	public:
		// Theo đuôi file, không phân biệt hoa thường. file là UTF-8.
		static SceneImporterSpec GetSpec(const std::string& file);
		// resourceManager tạo texture của vật liệu; nullptr thì bỏ qua texture. chooseScene: chỉ glTF có nhiều scene, xem
		// GltfSceneImporter.
		static std::unique_ptr<ISceneImporter> Create(
			SceneImporterSpec spec, CoreEngine::BaseResourceManager* resourceManager, SceneChooser chooseScene = {}
		);
	};
}
