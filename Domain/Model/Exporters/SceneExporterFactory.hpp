#pragma once
#include <Model/Formats/MeshExportOptions.hpp>
#include <Model/ISceneExporter.hpp>

#include <memory>
#include <optional>
#include <string>

namespace Model {
	enum class SceneExporterSpec {
		Gltf, // GltfSceneExporter: .gltf, .glb
		Stl,  // StlSceneExporter: .stl
		Ply,  // PlySceneExporter: .ply
		Obj,  // ObjSceneExporter: .obj
	};

	class SceneExporterFactory {
	public:
		// Theo đuôi file, không phân biệt hoa thường; rỗng khi không có exporter cho đuôi đó. file là UTF-8.
		static std::optional<SceneExporterSpec> GetSpec(const std::string& file);
		// mesh (đơn vị và trục của file) chỉ dùng cho định dạng chỉ giữ hình khối: Stl, Ply.
		static std::unique_ptr<ISceneExporter> Create(SceneExporterSpec spec, const MeshExportOptions& mesh = {});
	};
}
