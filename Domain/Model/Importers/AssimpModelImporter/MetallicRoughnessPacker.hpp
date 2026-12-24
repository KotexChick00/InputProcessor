#pragma once
#include <memory>
#include <vector>

namespace Model {
	// Ghép map metallic và map roughness riêng thành một ảnh như metallicRoughnessTexture của glTF.
	struct MetallicRoughnessPacker {
		// Pixel. stb tính cỡ ảnh PNG bằng int: ảnh lớn hơn nhiều làm tràn số và ghi ra ngoài vùng nhớ.
		static constexpr int MaxSize = 16384;

		// metallic, roughness: nội dung file ảnh (PNG, JPEG...), ảnh được đọc thành một kênh xám. Trả về PNG RGB: R = 255,
		// G = roughness, B = metallic, rộng và cao bằng ảnh lớn hơn (ảnh nhỏ được lấy mẫu gần nhất). nullptr cho một đầu vào:
		// kênh đó là 255. Trả nullptr khi một ảnh đưa vào không giải mã được, không có ảnh nào, ảnh ghép sẽ rộng hoặc cao quá
		// MaxSize pixel, hoặc không ghi được PNG.
		static std::shared_ptr<const std::vector<unsigned char>> Pack(
			const std::vector<unsigned char>* metallic, const std::vector<unsigned char>* roughness
		);
		// false: bytes không phải ảnh giải mã được.
		static bool CanRead(const std::vector<unsigned char>& bytes);
	};
}
