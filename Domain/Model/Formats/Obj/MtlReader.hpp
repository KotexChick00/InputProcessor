#pragma once
#include <Model/Formats/Obj/ObjDocument.hpp>

#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace Model {
	// Byte của file MTL thành các ObjMaterial. Không biết gì về engine.
	struct MtlReader {
		// Thêm vật liệu vào cuối materials; tên đã có thì giữ bản đầu. Thứ không đọc được nêu trong warnings, không lặp.
		static void Read(
			std::span<const std::byte> bytes, std::vector<ObjMaterial>& materials, std::vector<std::string>& warnings
		);
	};
}
