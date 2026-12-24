#include <Model/Formats/PolygonTriangulator.hpp>

#include <algorithm>
#include <cmath>
#include <numeric>

namespace Model {
	namespace {
		constexpr size_t MaxEarClippingCorners = 10000;

		// Âm khi c ở bên phải đường a -> b.
		double Cross(const glm::dvec2& a, const glm::dvec2& b, const glm::dvec2& c) {
			return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
		}

		// Đa giác chiếu lên mặt phẳng tọa độ gần song song với nó nhất, ngược chiều kim đồng hồ. Rỗng khi đa giác không có
		// diện tích.
		std::vector<glm::dvec2> Project(std::span<const glm::vec3> corners) {
			glm::dvec3 normal(0.0); // cách của Newell: đúng cả khi đa giác lõm
			for (size_t i = 0; i < corners.size(); ++i) {
				const glm::dvec3 current(corners[i]);
				const glm::dvec3 next(corners[(i + 1) % corners.size()]);
				normal += glm::cross(current, next);
			}
			const glm::dvec3 size = glm::abs(normal);
			const int axis = size.x >= size.y && size.x >= size.z ? 0 : (size.y >= size.z ? 1 : 2);
			if (!(size[axis] > 0.0) || !std::isfinite(size[axis])) return {};

			std::vector<glm::dvec2> points;
			points.reserve(corners.size());
			for (const glm::vec3& corner : corners) {
				const double u = corner[(axis + 1) % 3];
				const double v = corner[(axis + 2) % 3];
				points.emplace_back(normal[axis] > 0.0 ? u : -u, v);
			}
			return points;
		}

		bool IsConvex(const std::vector<glm::dvec2>& points) {
			const size_t count = points.size();
			for (size_t i = 0; i < count; ++i) {
				if (!(Cross(points[i], points[(i + 1) % count], points[(i + 2) % count]) > 0.0)) return false;
			}
			return true;
		}

		// Tai: góc lồi mà tam giác của nó không chứa đỉnh nào còn lại.
		bool IsEar(const std::vector<glm::dvec2>& points, const std::vector<std::uint32_t>& rest, size_t at) {
			const glm::dvec2& a = points[rest[(at + rest.size() - 1) % rest.size()]];
			const glm::dvec2& b = points[rest[at]];
			const glm::dvec2& c = points[rest[(at + 1) % rest.size()]];
			if (!(Cross(a, b, c) > 0.0)) return false;
			return std::ranges::none_of(rest, [&](std::uint32_t index) {
				const glm::dvec2& point = points[index];
				if (point == a || point == b || point == c) return false;
				return Cross(a, b, point) >= 0.0 && Cross(b, c, point) >= 0.0 && Cross(c, a, point) >= 0.0;
			});
		}
	}

	std::vector<std::array<std::uint32_t, 3>> TriangulatePolygon(std::span<const glm::vec3> corners, bool* isTooLarge) {
		std::vector<std::array<std::uint32_t, 3>> triangles;
		if (corners.size() < 3) return triangles;
		triangles.reserve(corners.size() - 2);

		std::vector<std::uint32_t> rest(corners.size());
		std::iota(rest.begin(), rest.end(), 0u);
		const std::vector<glm::dvec2> points = Project(corners);
		// Đa giác lồi (phần lớn các mặt) chia quạt được ngay.
		bool isConcave = !points.empty() && !IsConvex(points);
		if (isConcave && corners.size() > MaxEarClippingCorners) {
			isConcave = false;
			if (isTooLarge) *isTooLarge = true;
		}
		if (isConcave) {
			size_t at = 0;
			size_t tried = 0;
			while (rest.size() > 3 && tried < rest.size()) {
				if (IsEar(points, rest, at)) {
					triangles.push_back(
						{ rest[(at + rest.size() - 1) % rest.size()], rest[at], rest[(at + 1) % rest.size()] }
					);
					rest.erase(rest.begin() + static_cast<std::ptrdiff_t>(at));
					tried = 0;
				} else {
					++at;
					++tried;
				}
				at %= rest.size();
			}
		}
		// Phần còn lại: tam giác cuối, đa giác lồi, hoặc đa giác không chia tai được.
		for (size_t i = 1; i + 1 < rest.size(); ++i) triangles.push_back({ rest[0], rest[i], rest[i + 1] });
		return triangles;
	}
}
