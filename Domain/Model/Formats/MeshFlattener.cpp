#include <Model/Formats/MeshFlattener.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <utility>

namespace Model {
	namespace {
		// Cha luôn đứng trước con.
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

		// Mesh có skin dùng được: đỉnh nằm theo các khớp, không theo node.
		bool IsSkinned(const ImportedScene& scene, const ImportedMesh& mesh) {
			const CoreEngine::MeshData& data = mesh.Data;
			return mesh.Skin >= 0 && static_cast<size_t>(mesh.Skin) < scene.Skins.size()
				&& data.JointIndices.size() == data.Positions.size()
				&& data.JointWeights.size() == data.Positions.size();
		}

		// Ma trận đưa một đỉnh của mesh có skin về toạ độ cảnh.
		glm::mat4 SkinMatrix(
			const ImportedScene& scene, const std::vector<glm::mat4>& world, const ImportedMesh& mesh, size_t vertex
		) {
			const CoreEngine::MeshData& data = mesh.Data;
			const ImportedSkin& skin = scene.Skins[static_cast<size_t>(mesh.Skin)];
			glm::mat4 result(0.0f);
			for (int i = 0; i < 4; ++i) {
				const float weight = data.JointWeights[vertex][i];
				const float index = data.JointIndices[vertex][i];
				if (weight == 0.0f) continue;
				if (!(index >= 0.0f && index < static_cast<float>(skin.Joints.size()))) continue;
				const auto joint = static_cast<size_t>(index);
				const auto jointNode = static_cast<size_t>(skin.Joints[joint]);
				if (jointNode >= world.size() || joint >= skin.InverseBindMatrices.size()) continue;
				result += world[jointNode] * skin.InverseBindMatrices[joint] * weight;
			}
			return result;
		}

		bool IsFinite(const glm::vec3& value) {
			return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
		}

		void AddTriangles(FlatMesh& flat) {
			const CoreEngine::MeshData& data = flat.Mesh->Data;
			const size_t count = data.GetIndexCount();
			for (size_t first = 0; first + 3 <= count; first += 3) {
				std::array<unsigned int, 3> corners{};
				for (size_t i = 0; i < 3; ++i) {
					corners[i] = data.Indices.empty() ? static_cast<unsigned int>(first + i) : data.Indices[first + i];
					if (corners[i] >= data.Positions.size()) {
						throw FlattenError(
							"a mesh of node '" + flat.Node->Name + "' has an index outside its vertices"
						);
					}
					if (!IsFinite(flat.Positions[corners[i]])) {
						throw FlattenError("a vertex of node '" + flat.Node->Name + "' is not a finite number");
					}
				}
				if (glm::determinant(flat.LinearOf(corners[0])) < 0.0f) std::swap(corners[1], corners[2]);
				flat.Triangles.push_back(corners);
			}
		}
	}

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

	glm::vec3 TransformNormal(const glm::mat3& linear, const glm::vec3& normal) {
		const glm::dmat3 matrix(linear);
		// Ma trận phụ hợp nhân dấu định thức, như SkinNormalMatrix của shader: cùng hướng với nghịch đảo chuyển vị mà không
		// phải chia, nên vẫn có khi ma trận ép dẹt một chiều.
		const glm::dmat3 cofactor(
			glm::cross(matrix[1], matrix[2]), glm::cross(matrix[2], matrix[0]), glm::cross(matrix[0], matrix[1])
		);
		const double side = glm::dot(matrix[0], cofactor[0]) < 0.0 ? -1.0 : 1.0;
		const glm::dvec3 result = side * (cofactor * glm::dvec3(normal));
		const double length = glm::length(result);
		return length > 0.0 && std::isfinite(length) ? glm::vec3(result / length) : glm::vec3(0.0f);
	}

	std::vector<bool> FindShownNodes(const ImportedScene& scene) {
		std::vector<bool> shown(scene.Nodes.size());
		for (size_t i = 0; i < scene.Nodes.size(); ++i) {
			const ImportedNode& node = scene.Nodes[i];
			const auto parent = static_cast<size_t>(node.Parent);
			shown[i] = node.IsVisible && (node.Parent < 0 || (parent < i && shown[parent]));
		}
		return shown;
	}

	size_t CountShownMeshes(const ImportedScene& scene) {
		const std::vector<bool> shown = FindShownNodes(scene);
		size_t count = 0;
		for (size_t i = 0; i < scene.Nodes.size(); ++i) {
			if (shown[i]) count += scene.Nodes[i].Meshes.size();
		}
		return count;
	}

	std::vector<FlatMesh> FlattenMeshes(const ImportedScene& scene) {
		const std::vector<bool> shown = FindShownNodes(scene);
		const std::vector<glm::mat4> world = FindWorldMatrices(scene);
		std::vector<FlatMesh> meshes;
		for (size_t i = 0; i < scene.Nodes.size(); ++i) {
			if (!shown[i]) continue;
			for (const ImportedMesh& mesh : scene.Nodes[i].Meshes) {
				FlatMesh flat{ &scene.Nodes[i], &mesh, {}, {}, {} };
				flat.Positions.reserve(mesh.Data.Positions.size());
				const bool isSkinned = IsSkinned(scene, mesh);
				flat.Linear.reserve(isSkinned ? mesh.Data.Positions.size() : 1);
				if (!isSkinned) flat.Linear.emplace_back(world[i]);
				for (size_t vertex = 0; vertex < mesh.Data.Positions.size(); ++vertex) {
					const glm::mat4 matrix = isSkinned ? SkinMatrix(scene, world, mesh, vertex) : world[i];
					flat.Positions.emplace_back(matrix * glm::vec4(mesh.Data.Positions[vertex], 1.0f));
					if (isSkinned) flat.Linear.emplace_back(matrix);
				}
				AddTriangles(flat);
				if (!flat.Triangles.empty()) meshes.push_back(std::move(flat));
			}
		}
		if (meshes.empty()) throw FlattenError("there is no visible mesh");
		return meshes;
	}
}
