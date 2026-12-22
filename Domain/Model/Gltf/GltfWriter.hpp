#pragma once
#include <Model/Gltf/GltfDocument.hpp>

#include <string>
#include <vector>

namespace Model {
	// Ghi GltfDocument thành nội dung file. GltfReader đọc lại ra đúng document đó, trừ những phần không được ghi: Sparse,
	// HasMorphTargets và số skin, animation, camera.
	// Giá trị bằng mặc định của đặc tả thì không ghi. extensionsUsed tính từ những gì được ghi (và extensionsRequired).
	// Mọi số thực trong document phải hữu hạn: JSON không có NaN và vô cực.
	class GltfWriter {
	public:
		// Nội dung file .gltf. Dữ liệu của buffer không được ghi, chỉ Uri của nó.
		static std::string WriteJson(const GltfDocument& document);
		// Nội dung file .glb: dữ liệu của buffer đầu tiên thành chunk BIN. Ném GltfError khi file quá 4 GB.
		static std::vector<unsigned char> WriteGlb(const GltfDocument& document);
	};
}
