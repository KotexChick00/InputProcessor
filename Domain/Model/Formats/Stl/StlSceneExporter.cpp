#include <Logger/Logger.hpp>
#include <Model/Formats/MeshFlattener.hpp>
#include <Model/Formats/PendingFiles.hpp>
#include <Model/Formats/Stl/StlError.hpp>
#include <Model/Formats/Stl/StlSceneExporter.hpp>
#include <Model/Formats/Stl/StlWriter.hpp>
#include <Model/Utf8Path.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>

namespace Model {
	namespace {
		// Facet normal theo chiều đỉnh, (0, 0, 0) khi tam giác suy biến.
		glm::vec3 FacetNormal(const StlTriangle& triangle) {
			const glm::dvec3 origin(triangle.Vertices[0]);
			const glm::dvec3 cross =
				glm::cross(glm::dvec3(triangle.Vertices[1]) - origin, glm::dvec3(triangle.Vertices[2]) - origin);
			const double length = glm::length(cross);
			return length > 0.0 && std::isfinite(length) ? glm::vec3(cross / length) : glm::vec3(0.0f);
		}

		std::vector<StlTriangle> BuildTriangles(const ImportedScene& scene, const MeshExportOptions& options) {
			std::vector<StlTriangle> triangles;
			for (const FlatMesh& mesh : FlattenMeshes(scene)) {
				for (const std::array<unsigned int, 3>& corners : mesh.Triangles) {
					StlTriangle triangle;
					for (size_t i = 0; i < 3; ++i) {
						triangle.Vertices[i] = ToFileSpace(mesh.Positions[corners[i]], options);
						for (int axis = 0; axis < 3; ++axis) {
							// Đổi sang mm có thể vượt khoảng của float.
							if (!std::isfinite(triangle.Vertices[i][axis])) {
								throw StlError("a vertex of node '" + mesh.Node->Name + "' is not a finite number");
							}
						}
					}
					triangle.Normal = FacetNormal(triangle);
					triangles.push_back(triangle);
				}
			}
			return triangles;
		}

		bool IsDefaultMaterial(const ImportedMaterial& material) {
			const ImportedPhong defaults;
			const auto* phong = std::get_if<ImportedPhong>(&material.Shading);
			return phong && material.Sides != FaceSides::Double && material.BaseColor == glm::vec4(1.0f)
				&& !material.BaseColorTexture && !material.NormalTexture && material.Alpha == AlphaMode::Opaque
				&& phong->Ambient == defaults.Ambient && phong->Specular == defaults.Specular
				&& phong->Shininess == defaults.Shininess && phong->Emissive == defaults.Emissive
				&& !phong->SpecularTexture && !phong->EmissiveTexture;
		}

		// Có tam giác mà ba đỉnh mang normal khác nhau: bề mặt được tô mượt.
		bool IsSmooth(const CoreEngine::MeshData& data) {
			if (data.Normals.size() != data.Positions.size()) return false;
			const size_t count = data.GetIndexCount();
			for (size_t first = 0; first + 3 <= count; first += 3) {
				std::array<size_t, 3> corners{};
				for (size_t i = 0; i < 3; ++i) corners[i] = data.Indices.empty() ? first + i : data.Indices[first + i];
				if (std::ranges::any_of(corners, [&](size_t corner) { return corner >= data.Normals.size(); })) {
					continue;
				}
				const glm::vec3& normal = data.Normals[corners[0]];
				if (glm::distance(normal, data.Normals[corners[1]]) > 0.001f
					|| glm::distance(normal, data.Normals[corners[2]]) > 0.001f) {
					return true;
				}
			}
			return false;
		}
	}

	std::vector<std::string> StlSceneExporter::FindDropped(const ImportedScene& scene) const {
		const std::vector<bool> shown = FindShownNodes(scene);
		bool hasMaterials = false, hasColors = false, hasLights = false, hasCameras = false, hasSkins = false,
			 hasHidden = false, hasCoordinates = false, hasSmooth = false, hasTree = false;
		size_t meshCount = 0;
		for (size_t i = 0; i < scene.Nodes.size(); ++i) {
			const ImportedNode& node = scene.Nodes[i];
			hasLights = hasLights || !node.Lights.empty();
			hasCameras = hasCameras || node.Camera.has_value();
			if (!shown[i]) {
				hasHidden = hasHidden || !node.Meshes.empty();
				continue;
			}
			hasTree = hasTree || (!node.Meshes.empty() && (node.Parent >= 0 || !node.Name.empty()));
			for (const ImportedMesh& mesh : node.Meshes) {
				++meshCount;
				hasCoordinates = hasCoordinates || !mesh.Data.TextureCoordinates.empty();
				hasSmooth = hasSmooth || IsSmooth(mesh.Data);
				hasMaterials = hasMaterials || !IsDefaultMaterial(mesh.Material);
				hasColors = hasColors || mesh.HasVertexColors;
				hasSkins = hasSkins || mesh.Skin >= 0;
			}
		}

		std::vector<std::string> dropped;
		if (hasMaterials) dropped.emplace_back("STL holds no materials or textures");
		if (hasColors) dropped.emplace_back("STL holds no vertex colors");
		if (hasCoordinates) dropped.emplace_back("STL holds no texture coordinates");
		if (hasSmooth) dropped.emplace_back("STL holds one normal per triangle: smooth shading is not written");
		if (hasLights) dropped.emplace_back("STL holds no lights");
		if (hasCameras) dropped.emplace_back("STL holds no cameras");
		if (!scene.Animations.empty()) dropped.emplace_back("STL holds no animations");
		if (hasSkins) dropped.emplace_back("a skinned mesh is written in the pose of its joints");
		if (hasHidden) dropped.emplace_back("hidden meshes are not written");
		if (meshCount > 1 || hasTree) {
			dropped.emplace_back("STL has no scene tree: the meshes are written as one solid without names");
		}
		return dropped;
	}

	bool StlSceneExporter::ExportScene(const ImportedScene& scene, const char* file) {
		try {
			const std::vector<StlTriangle> triangles = BuildTriangles(scene, mOptions);
			const std::string header = std::format(
				"InputProcessor binary STL unit={} up={}",
				mOptions.Unit == LengthUnit::Millimeter ? "mm" : "m",
				mOptions.Up == UpAxis::Z ? "Z" : "Y"
			);
			const std::vector<std::byte> bytes = StlWriter::Write(header, triangles);
			PendingFiles files;
			files.Add(PathFromUtf8(file), bytes);
			files.Commit();
			IP_ENGINE_DEBUG("StlSceneExporter::ExportScene: Wrote {} triangles to '{}'", triangles.size(), file);
			return true;
		}
		// StlError: cảnh không ghi được. FileError và ngoại lệ khác: hệ thống file, hết bộ nhớ.
		catch (const std::exception& error) {
			IP_ENGINE_ERROR("StlSceneExporter::ExportScene: Failed to write '{}': {}", file, error.what());
			return false;
		}
	}
}
