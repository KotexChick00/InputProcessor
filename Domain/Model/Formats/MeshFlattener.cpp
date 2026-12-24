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

		// Ma trận đưa một đỉnh về toạ độ cảnh: của node, hoặc của các khớp khi mesh có skin dùng được.
		glm::mat4 VertexMatrix(
			const ImportedScene& scene,
			const std::vector<glm::mat4>& world,
			const ImportedMesh& mesh,
			size_t vertex,
			const glm::mat4& nodeMatrix
		) {
			const CoreEngine::MeshData& data = mesh.Data;
			const bool isSkinned = mesh.Skin >= 0 && static_cast<size_t>(mesh.Skin) < scene.Skins.size()
				&& data.JointIndices.size() == data.Positions.size()
				&& data.JointWeights.size() == data.Positions.size();
			if (!isSkinned) return nodeMatrix;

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
				if (glm::determinant(flat.Linear[corners[0]]) < 0.0f) std::swap(corners[1], corners[2]);
				flat.Triangles.push_back(corners);
			}
		}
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
				flat.Linear.reserve(mesh.Data.Positions.size());
				for (size_t vertex = 0; vertex < mesh.Data.Positions.size(); ++vertex) {
					const glm::mat4 matrix = VertexMatrix(scene, world, mesh, vertex, world[i]);
					flat.Positions.emplace_back(matrix * glm::vec4(mesh.Data.Positions[vertex], 1.0f));
					flat.Linear.emplace_back(matrix);
				}
				AddTriangles(flat);
				if (!flat.Triangles.empty()) meshes.push_back(std::move(flat));
			}
		}
		if (meshes.empty()) throw FlattenError("there is no visible mesh");
		return meshes;
	}
}
