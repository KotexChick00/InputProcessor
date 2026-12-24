#pragma once
#include <assimp/scene.h>
#include <glm/glm.hpp>
#include <Model/ImportedScene.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpCommon.hpp>
#include <vector>

namespace Model {
	// Đọc bone của các mesh Assimp trong một scene vào ImportedScene::Skins.
	class AssimpSkinReader {
	public:
		// nodes và result phải sống lâu hơn reader này. result chưa cần có node nào.
		AssimpSkinReader(const NodeIndices& nodes, ImportedScene& result);
		// Số của skin trong result.Skins; các mesh cùng khớp và cùng ma trận bind dùng chung một skin. -1 khi mesh không có
		// bone hoặc skin không dùng được (có cảnh báo). joints và weights: một phần tử mỗi đỉnh của mesh, rỗng khi trả về -1.
		int Read(const aiMesh& mesh, std::vector<glm::vec4>& joints, std::vector<glm::vec4>& weights);

	private:
		const NodeIndices& mNodes;
		ImportedScene& mResult;
	};
}
