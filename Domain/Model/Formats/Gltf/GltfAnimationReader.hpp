#pragma once
#include <Model/Formats/Gltf/GltfDocument.hpp>
#include <Model/ImportedScene.hpp>

namespace Model {
	// Đổi sampler của glTF thành các key của ImportedScene. CUBICSPLINE được lấy mẫu thành LINEAR, vì engine không có kiểu này.
	class GltfAnimationReader {
	public:
		// Kết quả chưa có Node. Ném GltfError khi dữ liệu sai: thời gian không tăng ngặt, thiếu giá trị, số vô hạn...
		static ImportedAnimationChannel Read(
			const GltfDocument& document, const GltfAnimationSampler& sampler, AnimatedProperty property
		);
	};
}
