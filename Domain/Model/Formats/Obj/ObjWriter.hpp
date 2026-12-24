#pragma once
#include <Model/Formats/Obj/ObjDocument.hpp>

#include <span>
#include <string>
#include <string_view>

namespace Model {
	// ObjDocument và ObjMaterial thành chữ của file OBJ, MTL. Không biết gì về engine. Tên được ghi nguyên: người gọi đưa
	// tên mà ObjReader, MtlReader đọc lại được.
	struct ObjWriter {
		// library: tên file .mtl (rỗng: không có). "o" được ghi khi Object đổi, "usemtl" khi Material đổi, chỉ số 0 không
		// ghi. Colors không rỗng thì mọi đỉnh ghi màu.
		static std::string WriteObj(const ObjDocument& document, std::string_view library);
		// Chỉ ghi các trường có giá trị. Vật liệu không có Pm, map_Pm, map_Pr được ghi "illum 2". NormalMap và BumpMap đều là
		// map_Bump (hoặc "norm" khi IsNorm); có cả hai thì theo NormalMap.
		static std::string WriteMtl(std::span<const ObjMaterial> materials);
	};
}
