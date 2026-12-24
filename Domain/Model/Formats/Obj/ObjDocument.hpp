#pragma once
#include <glm/glm.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Model {
	// Một góc của mặt. Chỉ số từ 0, đã kiểm; -1: góc không có.
	struct ObjCorner {
		std::uint32_t Position = 0;
		std::int32_t Coordinate = -1;
		std::int32_t Normal = -1;
	};

	struct ObjFace {
		std::uint32_t First = 0; // góc đầu trong ObjDocument::Corners
		std::uint32_t Count = 0;
		std::uint32_t Object = 0;    // chỉ số trong Objects
		std::uint32_t Group = 0;     // chỉ số trong Groups
		std::uint32_t Material = 0;  // chỉ số trong Materials
		std::uint32_t Smoothing = 0; // nhóm làm mượt, 0: normal phẳng
	};

	// Nội dung của file OBJ như file ghi.
	struct ObjDocument {
		std::vector<glm::vec3> Positions;
		std::vector<glm::vec3>
			Colors; // rỗng khi không đỉnh nào có màu; không thì cùng cỡ Positions, đỉnh không màu là trắng
		std::vector<bool> IsColored; // cùng cỡ Colors
		std::vector<glm::vec2> Coordinates;
		std::vector<glm::vec3> Normals;
		std::vector<ObjCorner> Corners;
		std::vector<ObjFace> Faces; // cả mặt dưới 3 đỉnh
		// Tên là byte của file, không chắc là UTF-8. Chỉ số 0: chưa đặt.
		std::vector<std::string> Objects{ "" };
		std::vector<std::string> Groups{ "" };
		std::vector<std::string> Materials{ "" };
		bool HasObjects = false; // có dòng "o" mang tên
		bool HasGroups = false;  // có dòng "g" mang tên
		std::vector<std::string> Libraries; // phần còn lại của mỗi dòng mtllib
		std::vector<std::string> Warnings;  // không lặp
	};

	// Một dòng map_ của file MTL.
	struct ObjTexture {
		std::string File; // như file ghi, không chắc là UTF-8
		bool Clamp = false;
		float BumpScale = 1.0f; // -bm
		// Chỉ ObjWriter dùng, cho normal map: ghi "norm" thay cho "map_Bump".
		bool IsNorm = false;
	};

	// Vật liệu của file MTL. Trường rỗng: file không ghi.
	struct ObjMaterial {
		std::string Name;
		std::optional<glm::vec3> Diffuse;  // Kd
		std::optional<glm::vec3> Specular; // Ks
		std::optional<glm::vec3> Emissive; // Ke
		std::optional<float> Shininess;    // Ns
		std::optional<float> Dissolve;     // d
		std::optional<float> Transparency; // Tr
		std::optional<float> Metallic;     // Pm
		std::optional<float> Roughness;    // Pr
		std::optional<ObjTexture> DiffuseMap;
		std::optional<ObjTexture> SpecularMap;
		std::optional<ObjTexture> EmissiveMap;
		std::optional<ObjTexture> NormalMap; // norm, map_Kn
		std::optional<ObjTexture> BumpMap;   // bump, map_Bump
		std::optional<ObjTexture> MetallicMap;
		std::optional<ObjTexture> RoughnessMap;
	};
}
