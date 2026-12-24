#pragma once
#include <assimp/scene.h>
#include <Model/ImportedScene.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpCommon.hpp>

namespace Model {
	// Đọc animation của một scene Assimp vào ImportedScene::Animations.
	class AssimpAnimationReader {
	public:
		// Mỗi aiAnimation thành một clip lặp; channel tìm node theo tên. Clip không còn channel nào thì không được thêm.
		static void Read(const aiScene& scene, const NodeIndices& nodes, ImportedScene& result);
	};
}
