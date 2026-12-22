#pragma once
#include <Model/Gltf/GltfDocument.hpp>
#include <Systems/Renderer/Components/MeshData.hpp>

#include <glm/glm.hpp>

namespace Model {
	// Đổi một primitive của glTF thành MeshData của engine: danh sách tam giác, V lật (gốc dưới-trái), đủ normal và tangent.
	class GltfMeshReader {
	public:
		// transform được áp lên đỉnh (ma trận đơn vị khi đỉnh giữ toạ độ của node). Kết quả rỗng khi primitive không có tam giác
		// nào. Ném GltfError khi dữ liệu sai.
		static CoreEngine::MeshData Read(const GltfDocument& document, const GltfPrimitive& primitive, const glm::mat4& transform);
	};
}
