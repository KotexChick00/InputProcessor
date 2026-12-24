#include <Logger/Logger.hpp>
#include <Model/Formats/PendingFiles.hpp>
#include <Model/Formats/Stl/StlError.hpp>
#include <Model/Formats/Stl/StlSceneExporter.hpp>
#include <Model/Formats/Stl/StlWriter.hpp>
#include <Model/Utf8Path.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <utility>

namespace Model {
	namespace {
		// Node hiện khi nó và mọi node cha đều hiện. Cha luôn đứng trước con.
		std::vector<bool> FindShownNodes(const ImportedScene& scene) {
			std::vector<bool> shown(scene.Nodes.size());
			for (size_t i = 0; i < scene.Nodes.size(); ++i) {
				const ImportedNode& node = scene.Nodes[i];
				const auto parent = static_cast<size_t>(node.Parent);
				shown[i] = node.IsVisible && (node.Parent < 0 || (parent < i && shown[parent]));
			}
			return shown;
		}

		std::vector<glm::mat4> FindWorldMatrices(const ImportedScene& scene) {
			std::vector<glm::mat4> world(scene.Nodes.size(), glm::mat4(1.0f));
			for (size_t i = 0; i < scene.Nodes.size(); ++i) {
				const ImportedNode& node = scene.Nodes[i];
				const glm::mat4 local = glm::translate(glm::mat4(1.0f), node.Position) * glm::mat4_cast(node.Rotation)
					* glm::scale(glm::mat4(1.0f), node.Scale);
				const auto parent = static_cast<size_t>(node.Parent);
				world[i] = node.Parent >= 0 && parent < i ? world[parent] * local : local;
			}
			return world;
		}

		class Triangulator {
		public:
			Triangulator(const ImportedScene& scene, StlExportOptions options)
				: mScene(scene)
				, mOptions(options)
				, mWorld(FindWorldMatrices(scene)) {}

			std::vector<StlTriangle> Build() {
				const std::vector<bool> shown = FindShownNodes(mScene);
				for (size_t i = 0; i < mScene.Nodes.size(); ++i) {
					if (!shown[i]) continue;
					for (const ImportedMesh& mesh : mScene.Nodes[i].Meshes) AddMesh(mScene.Nodes[i], mWorld[i], mesh);
				}
				if (mTriangles.empty()) throw StlError("there is no visible mesh");
				return std::move(mTriangles);
			}

		private:
			void AddMesh(const ImportedNode& node, const glm::mat4& world, const ImportedMesh& mesh) {
				const CoreEngine::MeshData& data = mesh.Data;
				const size_t count = data.GetIndexCount();
				for (size_t first = 0; first + 3 <= count; first += 3) {
					std::array<size_t, 3> corners{};
					for (size_t i = 0; i < 3; ++i) {
						corners[i] = data.Indices.empty() ? first + i : data.Indices[first + i];
						if (corners[i] >= data.Positions.size()) {
							throw StlError("a mesh of node '" + node.Name + "' has an index outside its vertices");
						}
					}

					StlTriangle triangle;
					bool isMirrored = false;
					for (size_t i = 0; i < 3; ++i) {
						const glm::mat4 matrix = VertexMatrix(mesh, corners[i], world);
						if (i == 0) isMirrored = glm::determinant(glm::mat3(matrix)) < 0.0f;
						triangle.Vertices[i] = ToFile(glm::vec3(matrix * glm::vec4(data.Positions[corners[i]], 1.0f)));
						for (int axis = 0; axis < 3; ++axis) {
							if (!std::isfinite(triangle.Vertices[i][axis])) {
								throw StlError("a vertex of node '" + node.Name + "' is not a finite number");
							}
						}
					}
					if (isMirrored) std::swap(triangle.Vertices[1], triangle.Vertices[2]);
					triangle.Normal = FacetNormal(triangle);
					mTriangles.push_back(triangle);
				}
			}

			// Ma trận đưa một đỉnh về toạ độ cảnh: của node, hoặc của các khớp khi mesh có skin dùng được.
			glm::mat4 VertexMatrix(const ImportedMesh& mesh, size_t vertex, const glm::mat4& world) const {
				const CoreEngine::MeshData& data = mesh.Data;
				const bool isSkinned = mesh.Skin >= 0 && static_cast<size_t>(mesh.Skin) < mScene.Skins.size()
					&& data.JointIndices.size() == data.Positions.size()
					&& data.JointWeights.size() == data.Positions.size();
				if (!isSkinned) return world;

				const ImportedSkin& skin = mScene.Skins[static_cast<size_t>(mesh.Skin)];
				glm::mat4 result(0.0f);
				for (int i = 0; i < 4; ++i) {
					const float weight = data.JointWeights[vertex][i];
					const float index = data.JointIndices[vertex][i];
					if (weight == 0.0f) continue;
					if (!(index >= 0.0f && index < static_cast<float>(skin.Joints.size()))) continue;
					const auto joint = static_cast<size_t>(index);
					const auto jointNode = static_cast<size_t>(skin.Joints[joint]);
					if (jointNode >= mWorld.size() || joint >= skin.InverseBindMatrices.size()) continue;
					result += mWorld[jointNode] * skin.InverseBindMatrices[joint] * weight;
				}
				return result;
			}

			glm::vec3 ToFile(const glm::vec3& value) const {
				glm::dvec3 result(value);
				if (mOptions.Up == StlUpAxis::Z) result = { result.x, -result.z, result.y };
				if (mOptions.Unit == StlLengthUnit::Millimeter) result *= 1000.0;
				return glm::vec3(result);
			}

			static glm::vec3 FacetNormal(const StlTriangle& triangle) {
				const glm::dvec3 origin(triangle.Vertices[0]);
				const glm::dvec3 cross =
					glm::cross(glm::dvec3(triangle.Vertices[1]) - origin, glm::dvec3(triangle.Vertices[2]) - origin);
				const double length = glm::length(cross);
				return length > 0.0 && std::isfinite(length) ? glm::vec3(cross / length) : glm::vec3(0.0f);
			}

			const ImportedScene& mScene;
			StlExportOptions mOptions;
			std::vector<glm::mat4> mWorld;
			std::vector<StlTriangle> mTriangles;
		};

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
			const std::vector<StlTriangle> triangles = Triangulator(scene, mOptions).Build();
			const std::string header = std::format(
				"InputProcessor binary STL unit={} up={}",
				mOptions.Unit == StlLengthUnit::Millimeter ? "mm" : "m",
				mOptions.Up == StlUpAxis::Z ? "Z" : "Y"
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
