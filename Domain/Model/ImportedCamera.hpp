#pragma once
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace Model {
	enum class CameraType {
		Perspective,
		Orthographic
	};

	// Mặt cắt xa (mét) của camera phối cảnh không giới hạn. glTF cho phép không nêu zfar; engine cần một số hữu hạn, và đây là số
	// lớn nhất mà Inspector của Editor nhận.
	inline constexpr float UnlimitedFarClip = 100000.0f;

	// Camera của một node: đặt ở gốc node, nhìn theo -Z, +Y hướng lên, như camera của engine và của glTF.
	struct ImportedCamera {
		CameraType Type = CameraType::Perspective;
		float FovY = glm::quarter_pi<float>(); // góc nhìn dọc (radian), chỉ Perspective
		float Height = 2.0f; // chiều cao nhìn thấy (mét), chỉ Orthographic
		float NearClip = 0.1f; // mét
		float FarClip = 0.0f; // mét; 0: không giới hạn, chỉ Perspective
		float AspectRatio = 0.0f; // rộng / cao; 0: file không nêu, theo khung nhìn, chỉ Perspective
		// false: AspectRatio chỉ là tỉ lệ của lần vẽ trước, khung nhìn mới quyết định tỉ lệ khi vẽ.
		bool HasFixedAspectRatio = false;
		float Exposure = 0.0f; // EV, chỉ file do engine xuất mới có

		// Vẽ được bằng engine và ghi được vào glTF.
		bool IsValid() const {
			if (!std::isfinite(NearClip) || !std::isfinite(FarClip) || !std::isfinite(Exposure)) return false;
			if (!(AspectRatio >= 0.0f) || !std::isfinite(AspectRatio)) return false;
			if (Type == CameraType::Orthographic) {
				if (AspectRatio == 0.0f) return false; // xmag của glTF là bắt buộc
				return Height > 0.0f && std::isfinite(Height) && NearClip >= 0.0f && FarClip > NearClip;
			}
			const float farClip = FarClip == 0.0f ? UnlimitedFarClip : FarClip;
			return FovY > 0.0f && FovY < glm::pi<float>() && NearClip > 0.0f && farClip > NearClip;
		}
	};
}
