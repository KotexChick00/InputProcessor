#pragma once
#include <cmath>
#include <string>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace Model {
	enum class LightType {
		Directional,
		Point,
		Spot
	};

	// Tầm (mét) của đèn điểm/spot không giới hạn. Theo KHR_lights_punctual đèn đó chiếu xa vô hạn; engine cần một số hữu hạn, đủ
	// lớn để ở cách 100 m vẫn còn 99,9% ánh sáng.
	inline constexpr float UnlimitedLightRange = 1000.0f;

	// Nguồn sáng đọc từ file model.
	// RenderModel::GetLights(): toạ độ thế giới (đã áp node transform).
	// ImportedNode::Lights: toạ độ cục bộ của node chứa đèn.
	struct ImportedLight {
		std::string Name;
		LightType Type = LightType::Directional;
		glm::vec3 Position{ 0.0f };
		// Hướng ánh sáng đi tới (không phải hướng về phía đèn). Point light không dùng.
		glm::vec3 Direction{ 0.0f, 0.0f, -1.0f };
		// Cường độ thật là Color * Intensity (candela, đèn directional: lux). Đọc bằng Assimp thì màu đã nhân sẵn cường độ và
		// Intensity là 1.
		glm::vec3 Color{ 1.0f };
		float Intensity = 1.0f;
		// Tầm chiếu của đèn điểm/spot: xa hơn thì không còn ánh sáng. 0: file không cho, đèn chiếu xa vô hạn.
		float Range = 0.0f;
		// Nửa góc nón (radian) như glTF KHR_lights_punctual. Chỉ dùng cho spot light.
		float InnerConeAngle = 0.0f;
		float OuterConeAngle = 0.0f;
		bool CastShadows = false; // chỉ file do engine xuất mới có

		// Đèn nằm ở gốc node và (trừ đèn điểm) chiếu theo -Z của node, như component đèn của engine và đèn của glTF. Đèn khác cần
		// một node con ở Position, xoay theo GetRotation().
		bool IsAlignedWithNode() const {
			if (glm::dot(Position, Position) > 1e-8f) return false;
			if (Type == LightType::Point) return true;
			// So độ dài hiệu hai vector: tích vô hướng gần như phẳng quanh 0 độ, ngưỡng 1e-4 của nó đã là 0,8 độ.
			return glm::length(glm::normalize(Direction) - glm::vec3(0.0f, 0.0f, -1.0f)) < 1e-4f;
		}

		// Phép xoay đưa -Z về Direction.
		glm::quat GetRotation() const {
			if (Type == LightType::Point || glm::dot(Direction, Direction) <= 1e-8f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
			const glm::vec3 direction = glm::normalize(Direction);
			const glm::vec3 up = std::fabs(direction.y) > 0.99f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
			return glm::quatLookAt(direction, up);
		}
	};
}
