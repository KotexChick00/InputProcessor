#include <Model/Formats/AsciiNumber.hpp>
#include <Model/Formats/Obj/MtlReader.hpp>
#include <Model/Formats/Obj/ObjText.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>

namespace Model {
	namespace {
		// Bỏ mà không cảnh báo: engine không dùng và hầu như file nào cũng có.
		bool IsSilent(std::string_view keyword) {
			static constexpr std::string_view Keywords[] = {
				"Ka", "map_Ka", "map_Ns", "disp", "refl", "Ni", "Tf", "illum", "sharpness"
			};
			return std::ranges::find(Keywords, keyword) != std::end(Keywords);
		}

		// Số hữu hạn; rỗng khi word không phải số như vậy.
		std::optional<float> ReadFinite(std::string_view word) {
			const std::optional<double> number = ParseNumber(word);
			if (!number) return std::nullopt;
			const float value = NarrowToFloat(*number);
			if (!std::isfinite(value)) return std::nullopt;
			return value;
		}

		class Parser {
		public:
			Parser(std::vector<ObjMaterial>& materials, std::vector<std::string>& warnings)
				: mMaterials(materials)
				, mWarnings(warnings) {}

			void ReadLine(std::string_view rest) {
				const std::string_view keyword = NextObjWord(rest);
				if (keyword.empty() || IsSilent(keyword)) return;
				if (keyword == "newmtl") {
					StartMaterial(TrimObjText(rest));
				} else if (mMaterial) {
					ReadStatement(keyword, rest);
				} else if (!mIsSkipping) {
					Warn("statements before the first 'newmtl' are skipped");
				}
			}

		private:
			void Warn(std::string message) { AddObjWarning(mWarnings, std::move(message)); }

			void StartMaterial(std::string_view name) {
				mMaterial = nullptr;
				mIsSkipping = true;
				if (name.empty()) {
					Warn("a material without a name is skipped");
				} else if (std::ranges::find(mMaterials, name, &ObjMaterial::Name) != mMaterials.end()) {
					Warn(
						std::format("the material '{}' is defined twice and the first one is used", QuoteObjText(name))
					);
				} else {
					mMaterial = &mMaterials.emplace_back();
					mMaterial->Name = name;
				}
			}

			void ReadStatement(std::string_view keyword, std::string_view rest) {
				ObjMaterial& material = *mMaterial;
				const bool isBump = keyword == "bump" || keyword == "map_Bump" || keyword == "map_bump";
				if (keyword == "Kd") ReadColor(keyword, rest, material.Diffuse);
				else if (keyword == "Ks") ReadColor(keyword, rest, material.Specular);
				else if (keyword == "Ke") ReadColor(keyword, rest, material.Emissive);
				else if (keyword == "Ns") ReadValue(keyword, rest, material.Shininess);
				else if (keyword == "d") ReadDissolve(rest, material.Dissolve);
				else if (keyword == "Tr") ReadValue(keyword, rest, material.Transparency);
				else if (keyword == "Pm") ReadValue(keyword, rest, material.Metallic);
				else if (keyword == "Pr") ReadValue(keyword, rest, material.Roughness);
				else if (keyword == "map_Kd") ReadTexture(keyword, rest, material.DiffuseMap);
				else if (keyword == "map_Ks") ReadTexture(keyword, rest, material.SpecularMap);
				else if (keyword == "map_Ke") ReadTexture(keyword, rest, material.EmissiveMap);
				else if (keyword == "norm" || keyword == "map_Kn") ReadTexture(keyword, rest, material.NormalMap);
				else if (isBump) ReadTexture(keyword, rest, material.BumpMap);
				else if (keyword == "map_Pm") ReadTexture(keyword, rest, material.MetallicMap);
				else if (keyword == "map_Pr") ReadTexture(keyword, rest, material.RoughnessMap);
				else Warn(std::format("'{}' of a material is not read", QuoteObjText(keyword)));
			}

			// Một số (xám) hoặc ba số; dạng "spectral" và "xyz" không đọc.
			void ReadColor(std::string_view keyword, std::string_view rest, std::optional<glm::vec3>& color) {
				std::array<float, 3> values{};
				size_t count = 0;
				bool isRead = true;
				for (std::string_view word = NextObjWord(rest); isRead && !word.empty(); word = NextObjWord(rest)) {
					const std::optional<float> number = ReadFinite(word);
					isRead = number && count < values.size();
					if (isRead) values[count++] = *number;
				}
				if (!isRead || (count != 1 && count != 3)) {
					Warn(std::format("'{}' that is not one or three numbers is not read", keyword));
					return;
				}
				color = count == 1 ? glm::vec3(values[0]) : glm::vec3(values[0], values[1], values[2]);
			}

			void ReadValue(std::string_view keyword, std::string_view rest, std::optional<float>& value) {
				const std::optional<float> number = ReadFinite(NextObjWord(rest));
				if (!number || !TrimObjText(rest).empty()) {
					Warn(std::format("'{}' that is not one number is not read", keyword));
					return;
				}
				value = number;
			}

			void ReadDissolve(std::string_view rest, std::optional<float>& value) {
				std::string_view afterOption = rest;
				if (NextObjWord(afterOption) == "-halo") {
					Warn("'d -halo' is read as a plain 'd'");
					rest = afterOption;
				}
				ReadValue("d", rest, value);
			}

			// "-o", "-s", "-t": một tới ba số. Số thứ hai và ba không lấy từ cuối dòng, vì đó là tên file.
			void ReadTransform(std::string_view option, std::string_view& rest) {
				const float neutral = option == "-s" ? 1.0f : 0.0f;
				int count = 0;
				bool isDefault = true;
				for (; count < 3; ++count) {
					std::string_view after = rest;
					const std::optional<float> number = ReadFinite(NextObjWord(after));
					if (!number || (count > 0 && TrimObjText(after).empty())) break;
					isDefault = isDefault && *number == neutral;
					rest = after;
				}
				if (count == 0 || !isDefault) WarnOption(option);
			}

			void WarnOption(std::string_view option) {
				Warn(std::format("the option '{}' of a texture is not applied", option));
			}

			// Đọc một tùy chọn cùng đối số khỏi rest; false khi rest bắt đầu bằng tên file.
			bool ReadOption(std::string_view& rest, ObjTexture& texture) {
				std::string_view after = rest;
				const std::string_view option = NextObjWord(after);
				if (option == "-clamp") {
					const std::string_view value = NextObjWord(after);
					texture.Clamp = value == "on";
					if (value != "on" && value != "off") WarnOption(option);
				} else if (option == "-bm") {
					const std::optional<float> scale = ReadFinite(NextObjWord(after));
					if (scale) texture.BumpScale = *scale;
					else WarnOption(option);
				} else if (option == "-o" || option == "-s" || option == "-t") {
					ReadTransform(option, after);
				} else if (option == "-mm") {
					const std::optional<float> base = ReadFinite(NextObjWord(after));
					const std::optional<float> gain = ReadFinite(NextObjWord(after));
					if (base != 0.0f || gain != 1.0f) WarnOption(option);
				} else if (option == "-imfchan" || option == "-type") {
					NextObjWord(after);
					WarnOption(option);
				} else if (option == "-blendu" || option == "-blendv" || option == "-cc" || option == "-boost"
					|| option == "-texres") {
					NextObjWord(after);
				} else {
					return false;
				}
				rest = after;
				return true;
			}

			// "[tùy chọn] tên": phần sau các tùy chọn là tên file, được có dấu cách.
			void ReadTexture(std::string_view keyword, std::string_view rest, std::optional<ObjTexture>& map) {
				ObjTexture texture;
				while (ReadOption(rest, texture)) {}
				texture.File = TrimObjText(rest);
				if (texture.File.empty()) {
					Warn(std::format("'{}' without a file name is skipped", keyword));
					return;
				}
				if (map && map->File != texture.File) {
					Warn("a material names two images for one map and the last one is used");
				}
				map = std::move(texture);
			}

			std::vector<ObjMaterial>& mMaterials;
			std::vector<std::string>& mWarnings;
			ObjMaterial* mMaterial = nullptr; // vật liệu đang đọc
			bool mIsSkipping = false;         // đang ở trong một "newmtl" bị bỏ
		};
	}

	void MtlReader::Read(
		std::span<const std::byte> bytes, std::vector<ObjMaterial>& materials, std::vector<std::string>& warnings
	) {
		if (std::ranges::find(bytes, std::byte{ 0 }) != bytes.end()) {
			AddObjWarning(warnings, "a material library is not a text file and is not read");
			return;
		}
		Parser parser(materials, warnings);
		ObjLines lines(bytes);
		std::string_view line;
		while (lines.Next(line)) parser.ReadLine(line);
	}
}
