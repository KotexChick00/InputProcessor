#pragma once
#include <assimp/commonMetaData.h>
#include <assimp/scene.h>
#include <Model/ImportedScene.hpp>
#include <format>
#include <string>
#include <unordered_map>

// Phần dùng chung của AssimpSceneImporter và các lớp đọc từng phần của một scene.
namespace Model {
	// Tên node -> chỉ số của nó trong ImportedScene::Nodes. Assimp trỏ tới node bằng tên.
	using NodeIndices = std::unordered_map<std::string, int>;

	// Số thứ tự là thứ tự duyệt trước từ root, đúng với thứ tự AssimpSceneImporter thêm node vào ImportedScene::Nodes.
	// Tên trùng giữ node đầu, và có cảnh báo trong result.
	inline NodeIndices IndexNodes(const aiNode& root, ImportedScene& result) {
		NodeIndices indices;
		int next = 0;
		const auto visit = [&](const auto& self, const aiNode& node) -> void {
			const std::string name = node.mName.C_Str();
			if (!indices.try_emplace(name, next++).second && !name.empty()) {
				result.Warn(
					std::format("several nodes are named '{}', what points to that name uses the first one", name)
				);
			}
			for (unsigned int i = 0; i < node.mNumChildren; i++) self(self, *node.mChildren[i]);
		};
		visit(visit, root);
		return indices;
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
