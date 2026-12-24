#pragma once
#include <Model/Formats/Stl/StlDocument.hpp>

#include <cstddef>
#include <span>

namespace Model {
	// Đọc file STL ASCII hoặc binary. Không biết gì về engine.
	class StlReader {
	public:
		// Ném StlError khi file không phải STL đọc được hoặc không có tam giác nào.
		static StlDocument Read(std::span<const std::byte> bytes);
	};
}
