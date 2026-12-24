#pragma once
#include <assimp/commonMetaData.h>
#include <assimp/scene.h>
#include <Model/ImportedScene.hpp>
#include <glm/glm.hpp>
#include <algorithm>
#include <format>
#include <optional>
#include <string>
#include <unordered_map>

// Phần dùng chung của AssimpSceneImporter và các lớp đọc từng phần của một scene.
namespace Model {
	// Tên node -> chỉ số của nó trong ImportedScene::Nodes, tên trùng có nhiều mục. Assimp trỏ tới node bằng tên.
	using NodeIndices = std::unordered_multimap<std::string, int>;

	// Số thứ tự là thứ tự duyệt trước từ root, đúng với thứ tự AssimpSceneImporter thêm node vào ImportedScene::Nodes.
	inline NodeIndices IndexNodes(const aiNode& root) {
		NodeIndices indices;
		int next = 0;
		const auto visit = [&](const auto& self, const aiNode& node) -> void {
			indices.emplace(node.mName.C_Str(), next++);
			for (unsigned int i = 0; i < node.mNumChildren; i++) self(self, *node.mChildren[i]);
		};
		visit(visit, root);
		return indices;
	}

	// Node mà tên này trỏ tới, nullopt khi không có. Tên trùng: node đầu, và có cảnh báo trong result.
	inline std::optional<int> LookUpNode(const NodeIndices& nodes, const std::string& name, ImportedScene& result) {
		const auto [begin, end] = nodes.equal_range(name);
		if (begin == end) return std::nullopt;
		if (std::next(begin) != end)
			result.Warn(std::format("two nodes are named '{}', what points to that name uses the first one", name));
		return std::min_element(begin, end, [](const auto& a, const auto& b) { return a.second < b.second; })->second;
	}

	// Bộ UV mà mesh được vẽ bằng: bộ đầu tiên có dữ liệu. COLLADA đánh số bộ theo file nên bộ 0 có thể trống.
	inline unsigned int GetCoordinateSet(const aiMesh* mesh) {
		for (unsigned int i = 0; i < AI_MAX_NUMBER_OF_TEXTURECOORDS; i++) {
			if (mesh->HasTextureCoords(i)) return i;
		}
		return 0;
	}

	// aiMatrix4x4 ghi theo hàng, glm theo cột.
	inline glm::mat4 ToGlm(const aiMatrix4x4& matrix) {
		return {
			matrix.a1,
			matrix.b1,
			matrix.c1,
			matrix.d1,
			matrix.a2,
			matrix.b2,
			matrix.c2,
			matrix.d2,
			matrix.a3,
			matrix.b3,
			matrix.c3,
			matrix.d3,
			matrix.a4,
			matrix.b4,
			matrix.c4,
			matrix.d4,
		};
	}

	// true: tên định dạng mà Assimp ghi cho scene có chứa name.
	inline bool IsSourceFormat(const aiScene& scene, const char* name) {
		aiString format;
		return scene.mMetaData && scene.mMetaData->Get(AI_METADATA_SOURCE_FORMAT, format)
			&& std::string(format.C_Str()).find(name) != std::string::npos;
	}

	// true: scene đọc từ file FBX.
	inline bool IsFbx(const aiScene& scene) {
		return IsSourceFormat(scene, "FBX");
	}
}
