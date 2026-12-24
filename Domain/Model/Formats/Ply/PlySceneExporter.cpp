#include <Logger/Logger.hpp>
#include <Model/Formats/MeshFlattener.hpp>
#include <Model/Formats/PendingFiles.hpp>
#include <Model/Formats/Ply/PlyError.hpp>
#include <Model/Formats/Ply/PlySceneExporter.hpp>
#include <Model/Formats/Ply/PlyWriter.hpp>
#include <Model/Utf8Path.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>

namespace Model {
	namespace {
		bool HasNormals(const ImportedMesh& mesh) {
			return !mesh.Data.Positions.empty() && mesh.Data.Normals.size() == mesh.Data.Positions.size();
		}

		bool HasCoordinates(const ImportedMesh& mesh) {
			return !mesh.Data.Positions.empty() && mesh.Data.TextureCoordinates.size() == mesh.Data.Positions.size();
		}

		bool HasColors(const ImportedMesh& mesh) {
			return mesh.HasVertexColors && !mesh.Data.Positions.empty()
				&& mesh.Data.Colors.size() == mesh.Data.Positions.size();
		}

		// Màu đỉnh nhân màu nền, đã mã hoá gamma như màu của vật liệu Phong, mỗi kênh 0..255.
		std::array<double, 4> ColorOf(const ImportedMesh& mesh, size_t vertex) {
			glm::vec4 color = mesh.Material.BaseColor;
			if (HasColors(mesh)) {
				const CoreEngine::ColorRGBA& own = mesh.Data.Colors[vertex];
				color *= glm::vec4(own.Red, own.Green, own.Blue, own.Alpha);
			}
			const bool isLinear = std::holds_alternative<ImportedPbr>(mesh.Material.Shading);
			std::array<double, 4> result{};
			for (int i = 0; i < 4; ++i) {
				// NaN thành 0.
				double value = color[i] > 0.0f ? std::min(static_cast<double>(color[i]), 1.0) : 0.0;
				if (isLinear && i < 3) value = std::pow(value, 1.0 / 2.2);
				result[static_cast<size_t>(i)] = std::round(value * 255.0);
			}
			return result;
		}

		// Normal theo ma trận nghịch đảo chuyển vị (đúng cả khi có shear hay lật hình), (0, 0, 0) khi ma trận suy biến.
		glm::vec3 TransformNormal(const glm::mat3& linear, const glm::vec3& normal) {
			const glm::dmat3 matrix(linear);
			if (glm::determinant(matrix) == 0.0) return glm::vec3(0.0f);
			const glm::dvec3 result = glm::transpose(glm::inverse(matrix)) * glm::dvec3(normal);
			const double length = glm::length(result);
			return length > 0.0 && std::isfinite(length) ? glm::vec3(result / length) : glm::vec3(0.0f);
		}

		void AddProperties(PlyElement& element, std::initializer_list<const char*> names, PlyType type) {
			for (const char* name : names) element.Properties.push_back({ name, type, std::nullopt, {}, {} });
		}

		PlyDocument BuildDocument(const ImportedScene& scene, const MeshExportOptions& options) {
			const std::vector<FlatMesh> meshes = FlattenMeshes(scene);
			// Normal chỉ được ghi khi mọi mesh có; UV và màu khi có mesh cần.
			bool hasNormals = true, hasCoordinates = false, hasColors = false;
			for (const FlatMesh& flat : meshes) {
				hasNormals = hasNormals && HasNormals(*flat.Mesh);
				hasCoordinates = hasCoordinates || HasCoordinates(*flat.Mesh);
				hasColors = hasColors || HasColors(*flat.Mesh) || flat.Mesh->Material.BaseColor != glm::vec4(1.0f);
			}

			PlyElement vertices{ "vertex", 0, {} };
			AddProperties(vertices, { "x", "y", "z" }, PlyType::Float32);
			if (hasNormals) AddProperties(vertices, { "nx", "ny", "nz" }, PlyType::Float32);
			if (hasCoordinates) AddProperties(vertices, { "s", "t" }, PlyType::Float32);
			if (hasColors) AddProperties(vertices, { "red", "green", "blue", "alpha" }, PlyType::Uint8);

			PlyElement faces{ "face", 0, {} };
			PlyProperty indices{ "vertex_indices", PlyType::Uint32, PlyType::Uint8, {}, { 0 } };

			const MeshExportOptions turnOnly{ LengthUnit::Meter, options.Up };
			for (const FlatMesh& flat : meshes) {
				const CoreEngine::MeshData& data = flat.Mesh->Data;
				const size_t first = vertices.Count;
				if (data.Positions.size() > std::numeric_limits<std::uint32_t>::max() - first) {
					throw PlyError("there are too many vertices for a PLY file");
				}
				for (size_t vertex = 0; vertex < data.Positions.size(); ++vertex) {
					const glm::vec3 position = ToFileSpace(flat.Positions[vertex], options);
					// Đổi sang mm có thể vượt khoảng của float.
					if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z)) {
						throw PlyError("a vertex of node '" + flat.Node->Name + "' is not a finite number");
					}
					size_t column = 0;
					const auto add = [&](double value) {
						vertices.Properties[column++].Values.push_back(value);
					};
					for (int i = 0; i < 3; ++i) add(position[i]);
					if (hasNormals) {
						const glm::vec3 normal =
							ToFileSpace(TransformNormal(flat.LinearOf(vertex), data.Normals[vertex]), turnOnly);
						for (int i = 0; i < 3; ++i) add(normal[i]);
					}
					if (hasCoordinates) {
						const glm::vec2 uv =
							HasCoordinates(*flat.Mesh) ? data.TextureCoordinates[vertex] : glm::vec2(0.0f);
						add(uv.x);
						add(uv.y);
					}
					if (hasColors) {
						for (const double channel : ColorOf(*flat.Mesh, vertex)) add(channel);
					}
				}
				vertices.Count += data.Positions.size();

				for (const std::array<unsigned int, 3>& corners : flat.Triangles) {
					for (const unsigned int corner : corners)
						indices.Values.push_back(static_cast<double>(first + corner));
					if (indices.Values.size() > std::numeric_limits<std::uint32_t>::max()) {
						throw PlyError("there are too many triangles for a PLY file");
					}
					indices.Offsets.push_back(static_cast<std::uint32_t>(indices.Values.size()));
					++faces.Count;
				}
			}
			faces.Properties.push_back(std::move(indices));

			PlyDocument document;
			document.Format = PlyFormat::BinaryLittleEndian;
			document.Comments.push_back(
				std::string("InputProcessor binary PLY unit=") + (options.Unit == LengthUnit::Millimeter ? "mm" : "m")
				+ " up=" + (options.Up == UpAxis::Z ? "Z" : "Y")
			);
			document.Elements.push_back(std::move(vertices));
			document.Elements.push_back(std::move(faces));
			return document;
		}

		// Vật liệu có gì ngoài màu nền (PLY chỉ giữ màu).
		bool HasMoreThanColor(const ImportedMaterial& material) {
			const ImportedPhong defaults;
			const auto* phong = std::get_if<ImportedPhong>(&material.Shading);
			return !phong || material.Sides == FaceSides::Double || material.BaseColorTexture || material.NormalTexture
				|| material.Alpha != AlphaMode::Opaque || phong->Ambient != defaults.Ambient
				|| phong->Specular != defaults.Specular || phong->Shininess != defaults.Shininess
				|| phong->Emissive != defaults.Emissive || phong->SpecularTexture || phong->EmissiveTexture;
		}
	}

	std::vector<std::string> PlySceneExporter::FindDropped(const ImportedScene& scene) const {
		const std::vector<bool> shown = FindShownNodes(scene);
		bool hasMaterials = false, hasLights = false, hasCameras = false, hasSkins = false, hasHidden = false,
			 hasNormals = false, lacksNormals = false, hasTree = false;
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
				hasNormals = hasNormals || HasNormals(mesh);
				lacksNormals = lacksNormals || !HasNormals(mesh);
				hasMaterials = hasMaterials || HasMoreThanColor(mesh.Material);
				hasSkins = hasSkins || mesh.Skin >= 0;
			}
		}

		std::vector<std::string> dropped;
		if (hasMaterials) dropped.emplace_back("PLY holds no materials or textures beyond the base color");
		if (hasNormals && lacksNormals) dropped.emplace_back("PLY writes no normals because some meshes have none");
		if (hasLights) dropped.emplace_back("PLY holds no lights");
		if (hasCameras) dropped.emplace_back("PLY holds no cameras");
		if (!scene.Animations.empty()) dropped.emplace_back("PLY holds no animations");
		if (hasSkins) dropped.emplace_back("PLY writes a skinned mesh in the pose of its joints");
		if (hasHidden) dropped.emplace_back("PLY does not write hidden meshes");
		if (meshCount > 1 || hasTree) {
			dropped.emplace_back("PLY has no scene tree: the meshes are written as one mesh without names");
		}
		return dropped;
	}

	bool PlySceneExporter::ExportScene(const ImportedScene& scene, const char* file) {
		try {
			const PlyDocument document = BuildDocument(scene, mOptions);
			const std::vector<std::byte> bytes = PlyWriter::Write(document);
			PendingFiles files;
			files.Add(PathFromUtf8(file), bytes);
			files.Commit();
			IP_ENGINE_DEBUG(
				"PlySceneExporter::ExportScene: Wrote {} vertices and {} triangles to '{}'",
				document.Elements[0].Count,
				document.Elements[1].Count,
				file
			);
			return true;
		}
		// PlyError, FlattenError: cảnh không ghi được. FileError và ngoại lệ khác: hệ thống file, hết bộ nhớ.
		catch (const std::exception& error) {
			IP_ENGINE_ERROR("PlySceneExporter::ExportScene: Failed to write '{}': {}", file, error.what());
			return false;
		}
	}
}
