#pragma once
#include <assimp/commonMetaData.h>
#include <assimp/scene.h>
#include <Model/ImportedScene.hpp>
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
