#pragma once
#include <Model/ImportedScene.hpp>

#include <optional>

namespace CoreEngine {
	class IAnimationTrack;
}

namespace Model {
	// Đổi một track của engine thành channel của ImportedScene. Engine đặt cách nội suy cho từng key và có thêm các kiểu Ease;
	// channel chỉ có một kiểu, Step hoặc Linear, nên track khác thế được lấy mẫu thành Linear.
	class AnimationTrackReader {
	public:
		// nullopt khi track không đổi vị trí, góc xoay hay tỉ lệ. Kết quả chưa có Node. track phải có key.
		// length: độ dài đặt sẵn của clip (AnimationClip::GetLength, giây), 0 là tới key cuối; key đứng sau nó bị cắt.
		static std::optional<ImportedAnimationChannel> Read(const CoreEngine::IAnimationTrack& track, float length);
	};
}
