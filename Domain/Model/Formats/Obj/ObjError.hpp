#pragma once
#include <stdexcept>
#include <string>

namespace Model {
	// Lỗi khi đọc hoặc ghi OBJ. Chỉ dùng bên trong Model/Formats/Obj: importer và exporter bắt nó, ghi log rồi trả về thất bại.
	class ObjError : public std::runtime_error {
	public:
		explicit ObjError(const std::string& message)
			: std::runtime_error(message) {}
	};
}
