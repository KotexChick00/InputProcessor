#pragma once
#include <glm/glm.hpp>

namespace Model {
	enum class LengthUnit {
		Meter,
		Millimeter
	};

	// Trục hướng lên của file.
	enum class UpAxis {
		Y,
		Z
	};

	// Đơn vị và trục của một file chỉ giữ hình khối (STL, PLY). Mặc định hợp với phần mềm in 3D.
	struct MeshExportOptions {
		LengthUnit Unit = LengthUnit::Millimeter;
		UpAxis Up = UpAxis::Z;
	};

	// Toạ độ của engine (mét, Y lên) thành toạ độ trong file.
	inline glm::vec3 ToFileSpace(const glm::vec3& value, const MeshExportOptions& options) {
		glm::dvec3 result(value);
		if (options.Up == UpAxis::Z) result = { result.x, -result.z, result.y };
		if (options.Unit == LengthUnit::Millimeter) result *= 1000.0;
		return glm::vec3(result);
	}

	// Chiều ngược lại.
	inline glm::vec3 ToEngineSpace(const glm::vec3& value, const MeshExportOptions& options) {
		const glm::vec3 turned = options.Up == UpAxis::Z ? glm::vec3(value.x, value.z, -value.y) : value;
		return turned * (options.Unit == LengthUnit::Millimeter ? 0.001f : 1.0f);
	}
}
