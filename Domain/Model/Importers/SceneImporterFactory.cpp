#include <Model/Gltf/GltfSceneImporter.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpSceneImporter.hpp>
#include <Model/Importers/SceneImporterFactory.hpp>
#include <Model/Utf8Path.hpp>

#include <utility>

namespace Model {
	SceneImporterSpec SceneImporterFactory::GetSpec(const std::string& file) {
		std::string extension = PathToUtf8(PathFromUtf8(file).extension());
		for (char& character : extension) {
			if (character >= 'A' && character <= 'Z') character = static_cast<char>(character - 'A' + 'a');
		}
		return extension == ".gltf" || extension == ".glb" ? SceneImporterSpec::Gltf : SceneImporterSpec::Assimp;
	}

	std::unique_ptr<ISceneImporter> SceneImporterFactory::Create(
		SceneImporterSpec spec, CoreEngine::BaseResourceManager* resourceManager, SceneChooser chooseScene
	) {
		if (spec == SceneImporterSpec::Gltf) {
			return std::make_unique<GltfSceneImporter>(resourceManager, std::move(chooseScene));
		}
		return std::make_unique<AssimpSceneImporter>(resourceManager);
	}
}
