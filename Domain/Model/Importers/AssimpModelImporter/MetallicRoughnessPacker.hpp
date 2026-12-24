#pragma once
#include <memory>
#include <vector>

namespace Model {
	// Ghép map metallic và map roughness riêng thành một ảnh như metallicRoughnessTexture của glTF.
	struct MetallicRoughnessPacker {
		// metallic, roughness: nội dung file ảnh (PNG, JPEG...), ảnh được đọc thành một kênh xám. Trả về PNG RGB: R = 255,
		// G = roughness, B = metallic, rộng và cao bằng ảnh lớn hơn (ảnh nhỏ được lấy mẫu gần nhất). nullptr cho một đầu vào:
		// kênh đó là 255. Trả nullptr khi một ảnh đưa vào không giải mã được, hoặc không có ảnh nào.
		static std::shared_ptr<const std::vector<unsigned char>> Pack(
			const std::vector<unsigned char>* metallic, const std::vector<unsigned char>* roughness
		);
	};
}
