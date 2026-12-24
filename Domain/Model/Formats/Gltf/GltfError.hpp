#pragma once
#include <stdexcept>
#include <string>

namespace Model {
	// Lỗi khi đọc hoặc ghi glTF. Chỉ dùng bên trong Model/Formats/Gltf: importer và exporter bắt nó, ghi log rồi trả về thất bại.
	class GltfError : public std::runtime_error {
	public:
		explicit GltfError(const std::string& message) : std::runtime_error(message) {}
	};
}
