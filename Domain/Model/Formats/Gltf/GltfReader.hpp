#pragma once
#include <Model/Formats/Gltf/GltfDocument.hpp>

#include <filesystem>
#include <span>

namespace Model {
	// Đọc file .gltf hoặc .glb (nhận ra bằng 4 byte đầu, không bằng đuôi file) thành GltfDocument và nạp các buffer.
	//
	// File là dữ liệu không tin cậy. Mọi chỉ số, mọi bufferView và cây node đã được kiểm khi hàm trả về; riêng accessor do
	// GltfAccessorReader kiểm lúc đọc. Sai thì ném GltfError nêu chỗ sai. extensionsRequired không được xét ở đây.
	class GltfReader {
	public:
		static GltfDocument ReadFile(const std::filesystem::path& file);
		// directory: thư mục chứa các file mà document trỏ tới.
		static GltfDocument Read(std::span<const unsigned char> bytes, const std::filesystem::path& directory);
	};
}
