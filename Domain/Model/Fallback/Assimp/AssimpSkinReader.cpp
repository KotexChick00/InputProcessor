#include "AssimpSkinReader.hpp"
#include <Systems/Renderer/Skinning/Skin.hpp>
#include <algorithm>
#include <cmath>
#include <format>
#include <optional>
#include <string>
#include <utility>

namespace Model {
	namespace {
		constexpr size_t MaxInfluences = 4; // số khớp mà một đỉnh của MeshData theo được

		struct Influence {
			size_t Joint = 0;
			float Weight = 0.0f;
		};

		bool IsFinite(const glm::mat4& matrix) {
			for (int column = 0; column < 4; column++) {
				if (glm::any(glm::isnan(matrix[column])) || glm::any(glm::isinf(matrix[column]))) return false;
			}
			return true;
		}

		// false khi hàng thứ tư không phải 0 0 0 1. Sai số làm tròn thì được sửa.
		bool MakeAffine(glm::mat4& matrix) {
			for (int column = 0; column < 4; column++) {
				const float expected = column == 3 ? 1.0f : 0.0f;
				if (std::abs(matrix[column][3] - expected) > 1e-4f) return false;
				matrix[column][3] = expected;
			}
			return true;
		}

		// nullopt khi skin không dùng được: mesh đứng ở bind pose, có cảnh báo trong result.
		std::optional<ImportedSkin> ReadJoints(const aiMesh& mesh, const NodeIndices& nodes, ImportedScene& result) {
			ImportedSkin skin;
			skin.Name = mesh.mName.C_Str();
			const auto refuse = [&](const std::string& reason) {
				result.Warn(
					std::format("the skin of mesh '{}' has {}, so the mesh stays in its bind pose", skin.Name, reason)
				);
				return std::nullopt;
			};
			if (mesh.mNumBones > CoreEngine::MAX_SKIN_JOINTS)
				return refuse(std::format("{} joints (limit {})", mesh.mNumBones, CoreEngine::MAX_SKIN_JOINTS));

			for (unsigned int i = 0; i < mesh.mNumBones; i++) {
				const aiBone& bone = *mesh.mBones[i];
				const std::string name = bone.mName.C_Str();
				const std::optional<int> node = LookUpNode(nodes, name, result);
				if (!node) return refuse(std::format("a joint '{}' that is not a node of the scene", name));
				// glTF đòi mỗi khớp là một node khác nhau: skin này mà xuất ra thì file không đọc lại được.
				if (std::find(skin.Joints.begin(), skin.Joints.end(), *node) != skin.Joints.end())
					return refuse(std::format("two joints on the node '{}'", name));
				glm::mat4 inverseBind = ToGlm(bone.mOffsetMatrix);
				if (!IsFinite(inverseBind)) return refuse("an inverse bind matrix that is not finite");
				if (!MakeAffine(inverseBind)) return refuse("an inverse bind matrix whose fourth row isn't 0 0 0 1");
				skin.Joints.push_back(*node);
				skin.InverseBindMatrices.push_back(inverseBind);
			}
			return skin;
		}

		// Assimp xếp trọng số theo bone, MeshData cần theo đỉnh: mỗi đỉnh giữ các trọng số lớn nhất, tổng bằng 1.
		void ReadWeights(
			const aiMesh& mesh, std::vector<glm::vec4>& joints, std::vector<glm::vec4>& weights, ImportedScene& result
		) {
			bool hasBadWeights = false, hasManyInfluences = false, hasFreeVertices = false;
			std::vector<std::vector<Influence>> influences(mesh.mNumVertices);
			for (unsigned int i = 0; i < mesh.mNumBones; i++) {
				const aiBone& bone = *mesh.mBones[i];
				for (unsigned int j = 0; j < bone.mNumWeights; j++) {
					const aiVertexWeight& weight = bone.mWeights[j];
					if (weight.mVertexId >= mesh.mNumVertices) continue;
					if (!std::isfinite(weight.mWeight) || weight.mWeight < 0.0f) hasBadWeights = true;
					else if (weight.mWeight > 0.0f) influences[weight.mVertexId].push_back({ i, weight.mWeight });
				}
			}

			joints.assign(mesh.mNumVertices, glm::vec4(0.0f));
			weights.assign(mesh.mNumVertices, glm::vec4(0.0f));
			for (size_t vertex = 0; vertex < influences.size(); vertex++) {
				std::vector<Influence>& all = influences[vertex];
				if (all.empty()) {
					hasFreeVertices = true;
					weights[vertex].x = 1.0f; // theo khớp đầu
					continue;
				}
				// stable_sort: các trọng số bằng nhau giữ thứ tự của file.
				std::stable_sort(all.begin(), all.end(), [](const Influence& a, const Influence& b) {
					return a.Weight > b.Weight;
				});
				if (all.size() > MaxInfluences) {
					hasManyInfluences = true;
					all.resize(MaxInfluences);
				}
				float sum = 0.0f;
				for (const Influence& influence : all) sum += influence.Weight;
				for (size_t k = 0; k < all.size(); k++) {
					const auto component = static_cast<glm::vec4::length_type>(k);
					joints[vertex][component] = static_cast<float>(all[k].Joint);
					weights[vertex][component] = all[k].Weight / sum;
				}
			}

			const std::string name = mesh.mName.C_Str();
			if (hasBadWeights) {
				result.Warn(
					std::format("mesh '{}' has skin weights that are negative or not finite, which count as 0", name)
				);
			}
			if (hasManyInfluences) {
				result.Warn(
					std::format(
						"mesh '{}' has vertices with more than 4 joint weights, only the 4 largest are read", name
					)
				);
			}
			if (hasFreeVertices) {
				result.Warn(
					std::format("mesh '{}' has vertices with no skin weight, which follow the first joint", name)
				);
			}
		}
	}

	AssimpSkinReader::AssimpSkinReader(const NodeIndices& nodes, ImportedScene& result)
		: mNodes(nodes)
		, mResult(result) {}

	int AssimpSkinReader::Read(const aiMesh& mesh, std::vector<glm::vec4>& joints, std::vector<glm::vec4>& weights) {
		joints.clear();
		weights.clear();
		if (!mesh.HasBones()) return -1;
		std::optional<ImportedSkin> skin = ReadJoints(mesh, mNodes, mResult);
		if (!skin) return -1;
		ReadWeights(mesh, joints, weights, mResult);

		std::vector<ImportedSkin>& skins = mResult.Skins;
		const auto known = std::find_if(skins.begin(), skins.end(), [&](const ImportedSkin& other) {
			return other.Joints == skin->Joints && other.InverseBindMatrices == skin->InverseBindMatrices;
		});
		const int index = static_cast<int>(known - skins.begin());
		if (known == skins.end()) skins.push_back(std::move(*skin));
		return index;
	}
}
