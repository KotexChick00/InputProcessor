#pragma once
#include <Model/Formats/Ply/PlyDocument.hpp>

#include <span>
#include <vector>

namespace Model {
	// Ghi một PlyDocument thành PLY nhị phân little-endian (Format bị bỏ qua). Ném PlyError khi một thuộc tính không đủ
	// giá trị cho element của nó, hay một list dài hơn kiểu đếm của nó chứa được.
	class PlyWriter {
	public:
		static std::vector<std::byte> Write(const PlyDocument& document);
	};
}
