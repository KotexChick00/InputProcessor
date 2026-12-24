#pragma once
#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace Model {
	// Chia một đa giác phẳng thành corners.size() - 2 tam giác (chỉ số trong corners), giữ chiều của đa giác. Đa giác lõm
	// được chia đúng hình; đa giác tự cắt hoặc suy biến chia hình quạt. Dưới 3 đỉnh: rỗng. Đa giác lõm hơn 10000 đỉnh
	// cũng chia quạt, vì chia tai tốn thời gian theo bình phương số đỉnh; khi đó *isTooLarge thành true.
	std::vector<std::array<std::uint32_t, 3>> TriangulatePolygon(
		std::span<const glm::vec3> corners, bool* isTooLarge = nullptr
	);
}
