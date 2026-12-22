#pragma once
#include <Model/ImportedScene.hpp>

#include <memory>
#include <string>
#include <vector>

namespace Model {
	// Một ảnh ở dạng mà glTF nhận: PNG hoặc JPEG.
	struct GltfImageFile {
		std::string Name; // tên file UTF-8, đuôi đúng với MimeType
		std::string MimeType;
		std::shared_ptr<const std::vector<unsigned char>> Bytes;

		// Đọc ảnh gốc của texture. PNG và JPEG giữ nguyên từng byte, loại khác đổi sang PNG. Ném GltfError khi không đọc được.
		static GltfImageFile Load(const ImportedTexture& texture);
	};
}
