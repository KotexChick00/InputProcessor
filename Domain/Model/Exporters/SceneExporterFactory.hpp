#pragma once
#include <Model/Formats/Stl/StlSceneExporter.hpp>
#include <Model/ISceneExporter.hpp>

#include <memory>
#include <optional>
#include <string>

namespace Model {
	enum class SceneExporterSpec {
		Gltf, // GltfSceneExporter: .gltf, .glb
		Stl,  // StlSceneExporter: .stl
	};

	class SceneExporterFactory {
	public:
		// Theo đuôi file, không phân biệt hoa thường; rỗng khi không có exporter cho đuôi đó. file là UTF-8.
		static std::optional<SceneExporterSpec> GetSpec(const std::string& file);
		// stl chỉ dùng cho SceneExporterSpec::Stl.
		static std::unique_ptr<ISceneExporter> Create(SceneExporterSpec spec, const StlExportOptions& stl = {});
	};
}
