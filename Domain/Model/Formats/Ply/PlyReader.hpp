#pragma once
#include <Model/Formats/Ply/PlyDocument.hpp>

#include <cstddef>
#include <functional>
#include <span>
#include <string_view>

namespace Model {
	// true khi cần giá trị của thuộc tính property thuộc element.
	using PlyPropertyFilter = std::function<bool(std::string_view element, std::string_view property)>;

	// Byte của file PLY (ASCII, binary little-endian hay big-endian) thành PlyDocument. Không biết gì về engine.
	class PlyReader {
	public:
		// Ném PlyError khi header hỏng hoặc dữ liệu không đủ như header nói. Thuộc tính mà isWanted trả false vẫn có
		// tên trong PlyDocument nhưng Values và Offsets rỗng. isWanted rỗng: lấy tất cả.
		static PlyDocument Read(std::span<const std::byte> bytes, const PlyPropertyFilter& isWanted = {});
	};
}
