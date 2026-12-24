#include <Model/Exporters/SceneExporterFactory.hpp>
#include <Model/Formats/Gltf/GltfSceneExporter.hpp>
#include <Model/Formats/Obj/ObjSceneExporter.hpp>
#include <Model/Formats/Ply/PlySceneExporter.hpp>
#include <Model/Formats/Stl/StlSceneExporter.hpp>
#include <Model/Utf8Path.hpp>

namespace Model {
	std::optional<SceneExporterSpec> SceneExporterFactory::GetSpec(const std::string& file) {
		std::string extension = PathToUtf8(PathFromUtf8(file).extension());
		for (char& character : extension) {
			if (character >= 'A' && character <= 'Z') character = static_cast<char>(character - 'A' + 'a');
		}
		if (extension == ".gltf" || extension == ".glb") return SceneExporterSpec::Gltf;
		if (extension == ".stl") return SceneExporterSpec::Stl;
		if (extension == ".ply") return SceneExporterSpec::Ply;
		if (extension == ".obj") return SceneExporterSpec::Obj;
		return std::nullopt;
	}

	std::unique_ptr<ISceneExporter> SceneExporterFactory::Create(
		SceneExporterSpec spec, const MeshExportOptions& mesh
	) {
		if (spec == SceneExporterSpec::Stl) return std::make_unique<StlSceneExporter>(mesh);
		if (spec == SceneExporterSpec::Ply) return std::make_unique<PlySceneExporter>(mesh);
		if (spec == SceneExporterSpec::Obj) return std::make_unique<ObjSceneExporter>();
		return std::make_unique<GltfSceneExporter>();
	}
}
