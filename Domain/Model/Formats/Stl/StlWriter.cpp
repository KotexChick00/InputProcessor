#include <Model/Formats/Stl/StlError.hpp>
#include <Model/Formats/Stl/StlWriter.hpp>

#include <cstdint>
#include <cstring>
#include <limits>

namespace Model {
	namespace {
		void AddBytes(std::vector<std::byte>& bytes, std::uint32_t value, int count) {
			for (int i = 0; i < count; ++i) bytes.push_back(static_cast<std::byte>((value >> (8 * i)) & 0xFF));
		}

		void AddVector(std::vector<std::byte>& bytes, const glm::vec3& value) {
			for (int i = 0; i < 3; ++i) {
				std::uint32_t bits = 0;
				std::memcpy(&bits, &value[i], sizeof(bits));
				AddBytes(bytes, bits, 4);
			}
		}
	}

	std::vector<std::byte> StlWriter::Write(const std::string& header, std::span<const StlTriangle> triangles) {
		if (triangles.size() > std::numeric_limits<std::uint32_t>::max()) {
			throw StlError("there are too many triangles for an STL file");
		}
		std::vector<std::byte> bytes(80);
		std::memcpy(bytes.data(), header.data(), std::min(header.size(), bytes.size()));
		bytes.reserve(84 + 50 * triangles.size());
		AddBytes(bytes, static_cast<std::uint32_t>(triangles.size()), 4);
		for (const StlTriangle& triangle : triangles) {
			AddVector(bytes, triangle.Normal);
			for (const glm::vec3& vertex : triangle.Vertices) AddVector(bytes, vertex);
			AddBytes(bytes, triangle.Attribute, 2);
		}
		return bytes;
	}
}
