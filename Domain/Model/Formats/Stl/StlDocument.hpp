#pragma once
#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace Model {
	// Dữ liệu thô của một file STL, chưa đổi gì sang engine.
	struct StlTriangle {
		glm::vec3 Normal{ 0.0f }; // (0, 0, 0) khi file không ghi
		std::array<glm::vec3, 3> Vertices{};
		std::uint16_t Attribute = 0; // hai byte thuộc tính của file binary, một số chương trình ghi màu vào đó
	};

	struct StlSolid {
		std::string Name; // như trong file, chưa chắc là UTF-8; file binary không có tên
		std::vector<StlTriangle> Triangles;
	};

	struct StlDocument {
		bool IsBinary = false;
		std::string Header; // 80 byte đầu của file binary, rỗng với ASCII
		std::vector<StlSolid> Solids;
		std::vector<std::string> Warnings;
	};
}
