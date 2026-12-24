#pragma once
#include <stdexcept>
#include <string>

namespace Model {
	// Lỗi khi đọc hoặc ghi STL. Chỉ dùng bên trong Model/Formats/Stl: importer và exporter bắt nó, ghi log rồi trả về thất bại.
	class StlError : public std::runtime_error {
	public:
		explicit StlError(const std::string& message)
			: std::runtime_error(message) {}
	};
}
