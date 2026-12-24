#pragma once
#include <stdexcept>
#include <string>

namespace Model {
	// Lỗi khi đọc hoặc ghi PLY. Chỉ dùng bên trong Model/Formats/Ply: importer và exporter bắt nó, ghi log rồi trả về thất bại.
	class PlyError : public std::runtime_error {
	public:
		explicit PlyError(const std::string& message)
			: std::runtime_error(message) {}
	};
}
