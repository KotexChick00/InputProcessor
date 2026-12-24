#include <Model/Formats/Gltf/GltfSceneImporter.hpp>
#include <Model/Formats/Stl/StlSceneImporter.hpp>
#include <Model/Fallback/Assimp/AssimpSceneImporter.hpp>
#include <Model/Importers/SceneImporterFactory.hpp>
#include <Model/Utf8Path.hpp>

#include <utility>

namespace Model {
	SceneImporterSpec SceneImporterFactory::GetSpec(const std::string& file) {
		std::string extension = PathToUtf8(PathFromUtf8(file).extension());
		for (char& character : extension) {
			if (character >= 'A' && character <= 'Z') character = static_cast<char>(character - 'A' + 'a');
		}
		if (extension == ".gltf" || extension == ".glb") return SceneImporterSpec::Gltf;
		return extension == ".stl" ? SceneImporterSpec::Stl : SceneImporterSpec::Assimp;
	}

	std::unique_ptr<ISceneImporter> SceneImporterFactory::Create(
		SceneImporterSpec spec, CoreEngine::BaseResourceManager* resourceManager, SceneChooser chooseScene
	) {
		if (spec == SceneImporterSpec::Gltf) {
			return std::make_unique<GltfSceneImporter>(resourceManager, std::move(chooseScene));
		}
		if (spec == SceneImporterSpec::Stl) return std::make_unique<StlSceneImporter>(); // STL không có texture
		return std::make_unique<AssimpSceneImporter>(resourceManager);
	}
}
