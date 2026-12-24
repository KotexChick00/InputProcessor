#pragma once
#include <Model/Formats/Ply/PlyDocument.hpp>

#include <cstddef>
#include <span>

namespace Model {
	// Byte của file PLY (ASCII, binary little-endian hay big-endian) thành PlyDocument. Không biết gì về engine.
	class PlyReader {
	public:
		// Ném PlyError khi header hỏng hoặc dữ liệu không đủ như header nói.
		static PlyDocument Read(std::span<const std::byte> bytes);
	};
}
