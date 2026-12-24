#pragma once
#include <Model/Formats/Stl/StlDocument.hpp>

#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace Model {
	// Tạo file STL binary (little-endian). Không biết gì về engine.
	class StlWriter {
	public:
		// header được cắt hoặc thêm byte 0 cho đủ 80 byte. Ném StlError khi quá nhiều tam giác cho định dạng.
		static std::vector<std::byte> Write(const std::string& header, std::span<const StlTriangle> triangles);
	};
}
