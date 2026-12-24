#pragma once
#include <Model/Formats/Gltf/GltfDocument.hpp>

#include <glm/gtc/type_ptr.hpp>

#include <span>
#include <vector>

namespace Model {
	// Đọc dữ liệu của accessor thành số thực hoặc chỉ số: mọi kiểu thành phần, normalized, byteStride và sparse.
	// Mọi vùng nhớ được kiểm trước khi đọc; accessor sai thì ném GltfError.
	class GltfAccessorReader {
	public:
		// document phải sống lâu hơn reader, và do GltfReader trả về hoặc có các chỉ số đúng.
		explicit GltfAccessorReader(const GltfDocument& document) : mDocument(document) {}

		// Count * số thành phần số thực, đặt sát nhau. Không dùng cho MAT2..MAT4 (cột của chúng có thể có phần đệm).
		std::vector<float> ReadFloats(int accessor, GltfAccessorType expected) const;
		// Accessor MAT4 số thực (không chuẩn hoá), ví dụ inverse bind matrix.
		std::vector<glm::mat4> ReadMatrices(int accessor) const;
		// Accessor SCALAR gồm số nguyên không dấu.
		std::vector<unsigned int> ReadIndices(int accessor) const;
		// Các byte của một bufferView (dữ liệu của document, không chép).
		std::span<const unsigned char> ReadBytes(int bufferView) const;

		static int GetComponentCount(GltfAccessorType type);
		static int GetComponentSize(GltfComponentType type); // byte

	private:
		const GltfDocument& mDocument;
	};
}
