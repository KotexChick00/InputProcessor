#pragma once
#include <Model/ImportedScene.hpp>

#include <array>
#include <stdexcept>

namespace Model {
	// Cảnh không gộp được thành tam giác.
	class FlattenError : public std::runtime_error {
	public:
		explicit FlattenError(const std::string& message)
			: std::runtime_error(message) {}
	};

	// Một mesh đang hiện, đưa về toạ độ cảnh (mét, Y lên). Đỉnh dùng chung được giữ.
	struct FlatMesh {
		const ImportedNode* Node = nullptr;
		const ImportedMesh* Mesh = nullptr;
		std::vector<glm::vec3> Positions; // một cho mỗi đỉnh của mesh; mesh có skin ở tư thế các khớp
		// Phần 3x3 của ma trận đã đặt đỉnh, để biến đổi normal: một cho mỗi đỉnh khi mesh có skin, không thì một chung.
		std::vector<glm::mat3> Linear;
		std::vector<std::array<unsigned int, 3>> Triangles; // đã đảo chiều khi ma trận lật hình

		const glm::mat3& LinearOf(size_t vertex) const { return Linear[Linear.size() == 1 ? 0 : vertex]; }
	};

	// Mesh có giá trị đó cho mọi đỉnh. HasColors: và màu đỉnh được dùng.
	bool HasNormals(const ImportedMesh& mesh);
	bool HasCoordinates(const ImportedMesh& mesh);
	bool HasColors(const ImportedMesh& mesh);

	// Normal theo hướng của ma trận nghịch đảo chuyển vị (đúng cả khi có shear hay lật hình, và khi ma trận ép dẹt một
	// chiều), (0, 0, 0) khi không còn mặt phẳng nào.
	glm::vec3 TransformNormal(const glm::mat3& linear, const glm::vec3& normal);

	// Node hiện khi nó và mọi node cha đều hiện.
	std::vector<bool> FindShownNodes(const ImportedScene& scene);
	size_t CountShownMeshes(const ImportedScene& scene);

	// Mọi mesh đang hiện có tam giác, theo thứ tự node. Ném FlattenError khi một tam giác dùng chỉ số ngoài khoảng hoặc
	// đỉnh không hữu hạn, và khi không có tam giác nào.
	std::vector<FlatMesh> FlattenMeshes(const ImportedScene& scene);
}
