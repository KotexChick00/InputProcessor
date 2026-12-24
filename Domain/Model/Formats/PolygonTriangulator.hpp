#pragma once
#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace Model {
	// Chia một đa giác phẳng thành corners.size() - 2 tam giác (chỉ số trong corners), giữ chiều của đa giác. Đa giác lõm
	// được chia đúng hình; đa giác tự cắt hoặc suy biến chia hình quạt. Dưới 3 đỉnh: rỗng.
	std::vector<std::array<std::uint32_t, 3>> TriangulatePolygon(std::span<const glm::vec3> corners);
}
