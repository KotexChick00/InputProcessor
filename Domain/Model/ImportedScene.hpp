#pragma once
#include <Model/ImportedLight.hpp>
#include <Systems/Renderer/Components/MeshData.hpp>
#include <Systems/Renderer/Resource/ITexture.hpp>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <memory>
#include <string>
#include <vector>

namespace Model {
	// Vật liệu của một mesh trong file model (tương ứng PhongMaterialData của ECS).
	struct ImportedMaterial {
		glm::vec4 BaseColor{ 1.0f }; // alpha < 1: mesh được vẽ có blending
		glm::vec3 Specular{ 0.3f };
		float Shininess = 32.0f;
		// Texture thuộc resource manager của renderer (mượn, không sở hữu). nullptr nếu không có.
		CoreEngine::ITexture* DiffuseTexture = nullptr;
		CoreEngine::ITexture* SpecularTexture = nullptr;
	};

	// Một mesh của node: hình học theo toạ độ cục bộ của node, sẵn sàng đưa vào MeshComponent.
	struct ImportedMesh {
		std::string Name;
		CoreEngine::MeshData Data;
		ImportedMaterial Material;
		bool HasVertexColors = false;
	};

	// Một node của file model, giữ nguyên transform cục bộ (không áp vào đỉnh).
	struct ImportedNode {
		std::string Name;
		int Parent = -1; // chỉ số node cha trong ImportedScene::Nodes, -1 = node gốc

		// Transform cục bộ so với node cha (TRS tách từ ma trận của file).
		glm::vec3 Position{ 0.0f };
		glm::quat Rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
		glm::vec3 Scale{ 1.0f };
		// true: ma trận gốc có shear mà TRS không biểu diễn được, shear bị bỏ.
		bool HasShear = false;

		std::vector<ImportedMesh> Meshes;
		// Đèn gắn với node, vị trí/hướng theo toạ độ cục bộ của node.
		std::vector<ImportedLight> Lights;
	};

	// Kết quả đọc file theo cây node. Node cha luôn đứng trước node con trong Nodes.
	struct ImportedScene {
		std::vector<ImportedNode> Nodes;
		// true: file quá nhiều node nên đã gộp thành 1 node với đỉnh/đèn theo toạ độ thế giới.
		bool Flattened = false;

		size_t CountMeshes() const {
			size_t count = 0;
			for (const ImportedNode& node : Nodes) count += node.Meshes.size();
			return count;
		}
	};

	class ISceneImporter {
	public:
		virtual ~ISceneImporter() = default;
		// nullptr nếu không đọc được file.
		// Nếu số entity cần để dựng cây (node + mesh + đèn) vượt maxEntities thì gộp thành 1 node (Flattened)
		// để không vượt giới hạn component của ECS.
		virtual std::unique_ptr<ImportedScene> ImportScene(const char* file, size_t maxEntities) = 0;
	};
}
