#include <Model/Exporters/SceneExporterFactory.hpp>
#include <Model/Formats/Gltf/GltfSceneExporter.hpp>
#include <Model/Utf8Path.hpp>

namespace Model {
	std::optional<SceneExporterSpec> SceneExporterFactory::GetSpec(const std::string& file) {
		std::string extension = PathToUtf8(PathFromUtf8(file).extension());
		for (char& character : extension) {
			if (character >= 'A' && character <= 'Z') character = static_cast<char>(character - 'A' + 'a');
		}
		if (extension == ".gltf" || extension == ".glb") return SceneExporterSpec::Gltf;
		if (extension == ".stl") return SceneExporterSpec::Stl;
		return std::nullopt;
	}

	std::unique_ptr<ISceneExporter> SceneExporterFactory::Create(SceneExporterSpec spec, const StlExportOptions& stl) {
		if (spec == SceneExporterSpec::Stl) return std::make_unique<StlSceneExporter>(stl);
		return std::make_unique<GltfSceneExporter>();
	}
}
