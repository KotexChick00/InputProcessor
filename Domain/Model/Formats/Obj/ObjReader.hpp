#pragma once
#include <Model/Formats/Obj/ObjDocument.hpp>

#include <cstddef>
#include <span>

namespace Model {
	// Byte của file OBJ thành ObjDocument. Không biết gì về engine.
	struct ObjReader {
		// Ném ObjError khi file không có đỉnh, không phải file chữ, có dòng v, vt, vn hỏng hoặc chỉ số sai.
		static ObjDocument Read(std::span<const std::byte> bytes);
	};
}
