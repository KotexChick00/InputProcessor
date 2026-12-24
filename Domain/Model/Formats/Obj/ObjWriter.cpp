#include <Model/Formats/Obj/ObjWriter.hpp>

#include <array>
#include <charconv>
#include <cstddef>

namespace Model {
	namespace {
		// " " rồi số ngắn nhất mà đọc lại đúng, không phụ thuộc locale.
		void AddNumber(std::string& text, float value) {
			std::array<char, 32> buffer{};
			const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
			text += ' ';
			text.append(buffer.data(), result.ptr);
		}

		template <class TVector> void AddNumbers(std::string& text, const TVector& values) {
			for (int i = 0; i < TVector::length(); ++i) AddNumber(text, values[i]);
		}

		void AddLine(std::string& text, std::string_view keyword, std::string_view rest) {
			text += keyword;
			text += ' ';
			text += rest;
			text += '\n';
		}

		// "v", "v/vt", "v//vn" hoặc "v/vt/vn", chỉ số từ 1.
		void AddCorner(std::string& text, const ObjCorner& corner) {
			text += ' ';
			text += std::to_string(std::size_t{ corner.Position } + 1);
			if (corner.Coordinate < 0 && corner.Normal < 0) return;
			text += '/';
			if (corner.Coordinate >= 0) text += std::to_string(static_cast<std::size_t>(corner.Coordinate) + 1);
			if (corner.Normal < 0) return;
			text += '/';
			text += std::to_string(static_cast<std::size_t>(corner.Normal) + 1);
		}

		void AddColor(std::string& text, std::string_view keyword, const std::optional<glm::vec3>& color) {
			if (!color) return;
			text += keyword;
			AddNumbers(text, *color);
			text += '\n';
		}

		void AddValue(std::string& text, std::string_view keyword, const std::optional<float>& value) {
			if (!value) return;
			text += keyword;
			AddNumber(text, *value);
			text += '\n';
		}

		// isBump: ghi "-bm".
		void AddMap(
			std::string& text, std::string_view keyword, const std::optional<ObjTexture>& map, bool isBump = false
		) {
			if (!map) return;
			text += keyword;
			if (map->Clamp) text += " -clamp on";
			if (isBump) {
				text += " -bm";
				AddNumber(text, map->BumpScale);
			}
			text += ' ';
			text += map->File;
			text += '\n';
		}
	}

	std::string ObjWriter::WriteObj(const ObjDocument& document, std::string_view library) {
		std::string text = "# InputProcessor OBJ, unit: m, up: Y\n";
		if (!library.empty()) AddLine(text, "mtllib", library);
		for (std::size_t i = 0; i < document.Positions.size(); ++i) {
			text += 'v';
			AddNumbers(text, document.Positions[i]);
			if (!document.Colors.empty()) AddNumbers(text, document.Colors[i]);
			text += '\n';
		}
		for (const glm::vec2& coordinate : document.Coordinates) {
			text += "vt";
			AddNumbers(text, coordinate);
			text += '\n';
		}
		for (const glm::vec3& normal : document.Normals) {
			text += "vn";
			AddNumbers(text, normal);
			text += '\n';
		}

		std::uint32_t object = 0, material = 0;
		for (const ObjFace& face : document.Faces) {
			if (face.Object != object) {
				object = face.Object;
				AddLine(text, "o", document.Objects[object]);
			}
			if (face.Material != material) {
				material = face.Material;
				AddLine(text, "usemtl", document.Materials[material]);
			}
			text += 'f';
			for (std::uint32_t i = 0; i < face.Count; ++i) {
				AddCorner(text, document.Corners[std::size_t{ face.First } + i]);
			}
			text += '\n';
		}
		return text;
	}

	std::string ObjWriter::WriteMtl(std::span<const ObjMaterial> materials) {
		std::string text;
		for (const ObjMaterial& material : materials) {
			AddLine(text, "newmtl", material.Name);
			AddColor(text, "Kd", material.Diffuse);
			AddColor(text, "Ks", material.Specular);
			AddValue(text, "Ns", material.Shininess);
			AddColor(text, "Ke", material.Emissive);
			AddValue(text, "d", material.Dissolve);
			AddValue(text, "Tr", material.Transparency);
			AddValue(text, "Pm", material.Metallic);
			AddValue(text, "Pr", material.Roughness);
			if (!material.Metallic && !material.MetallicMap && !material.RoughnessMap) text += "illum 2\n";
			AddMap(text, "map_Kd", material.DiffuseMap);
			AddMap(text, "map_Ks", material.SpecularMap);
			AddMap(text, "map_Ke", material.EmissiveMap);
			const std::optional<ObjTexture>& normal = material.NormalMap ? material.NormalMap : material.BumpMap;
			AddMap(text, normal && normal->IsNorm ? "norm" : "map_Bump", normal, true);
			AddMap(text, "map_Pm", material.MetallicMap);
			AddMap(text, "map_Pr", material.RoughnessMap);
		}
		return text;
	}
}
