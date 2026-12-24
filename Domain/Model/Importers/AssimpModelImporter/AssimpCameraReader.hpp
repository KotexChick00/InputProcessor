#pragma once
#include <assimp/scene.h>
#include <Model/ImportedScene.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpCommon.hpp>

namespace Model {
	// Đọc camera của một scene Assimp vào các node của ImportedScene.
	class AssimpCameraReader {
	public:
		// Gắn mỗi camera vào node cùng tên. Camera không nằm ở gốc node hoặc không nhìn theo -Z, +Y hướng lên (như mọi
		// camera của FBX) thì nằm trên một node con thêm vào cuối result.Nodes, tên bằng tên camera.
		static void Read(const aiScene& scene, const NodeIndices& nodes, ImportedScene& result);
	};
}
