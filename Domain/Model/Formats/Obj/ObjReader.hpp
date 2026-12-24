#pragma once
#include <Model/Formats/Obj/ObjDocument.hpp>

#include <cstddef>
#include <span>

namespace Model {
	// Byte của file OBJ thành ObjDocument. Không biết gì về engine.
	struct ObjReader {
		// Ném ObjError khi file không có đỉnh, không phải file chữ, có dòng v, vt, vn hỏng, chỉ số đỉnh sai hoặc chỉ số
		// không phải số nguyên. Chỉ số vt, vn không trỏ tới đâu: góc không có nó, kèm một cảnh báo.
		static ObjDocument Read(std::span<const std::byte> bytes);
	};
}
