#pragma once
#include <Model/Formats/Gltf/GltfDocument.hpp>
#include <Systems/Renderer/Components/MeshData.hpp>

#include <glm/glm.hpp>

namespace Model {
	// Những gì của trọng số khớp phải sửa hay bỏ, để importer báo lại.
	struct GltfSkinIssues {
		bool ExtraInfluences = false; // có JOINTS_1: quá 4 khớp một đỉnh
		bool ZeroWeights = false;     // đỉnh không có trọng số nào
		bool BadWeights = false;      // trọng số âm hoặc không phải số
	};

	// Đổi một primitive của glTF thành MeshData của engine: danh sách tam giác, V lật (gốc dưới-trái), đủ normal và tangent.
	class GltfMeshReader {
	public:
		// transform được áp lên đỉnh (ma trận đơn vị khi đỉnh giữ toạ độ của node). Kết quả rỗng khi primitive không có tam giác
		// nào. Ném GltfError khi dữ liệu sai.
		// jointCount khác 0 (mesh được skin với một skin có ngần ấy khớp): đọc thêm JOINTS_0 và WEIGHTS_0, trọng số mỗi
		// đỉnh được chuẩn hoá về tổng 1. Bằng 0 thì bỏ qua chúng.
		static CoreEngine::MeshData Read(
			const GltfDocument& document,
			const GltfPrimitive& primitive,
			const glm::mat4& transform,
			size_t jointCount = 0,
			GltfSkinIssues* issues = nullptr
		);
	};
}
