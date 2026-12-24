#pragma once
#include <Model/Formats/Obj/ObjDocument.hpp>

#include <cstddef>
#include <span>

namespace Model {
	// Byte của file OBJ thành ObjDocument. Không biết gì về engine.
	struct ObjReader {
		// Ném ObjError khi file không có đỉnh nào đọc được, không phải file chữ (có byte NUL, trừ byte NUL ở cuối file),
		// có dòng vt, vn hỏng, chỉ số đỉnh sai hoặc chỉ số không phải số nguyên. Dòng v hỏng giữ chỗ là một đỉnh không
		// hữu hạn, kèm một cảnh báo. Chỉ số vt, vn không trỏ tới đâu: góc không có nó, kèm một cảnh báo.
		static ObjDocument Read(std::span<const std::byte> bytes);
	};
}
