#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Model {
	// Dữ liệu thô của một file PLY, chưa đổi gì sang engine.
	enum class PlyType {
		Int8,
		Uint8,
		Int16,
		Uint16,
		Int32,
		Uint32,
		Float32,
		Float64
	};

	enum class PlyFormat {
		Ascii,
		BinaryLittleEndian,
		BinaryBigEndian
	};

	// Số byte của một giá trị trong file nhị phân.
	inline size_t PlyTypeSize(PlyType type) {
		switch (type) {
		case PlyType::Int8:
		case PlyType::Uint8:   return 1;
		case PlyType::Int16:
		case PlyType::Uint16:  return 2;
		case PlyType::Int32:
		case PlyType::Uint32:
		case PlyType::Float32: return 4;
		case PlyType::Float64: return 8;
		}
		return 0;
	}

	struct PlyProperty {
		std::string Name;
		PlyType Type = PlyType::Float32; // kiểu giá trị, hay kiểu mỗi mục của list
		std::optional<PlyType> CountType; // có: thuộc tính là list
		std::vector<double> Values; // một giá trị mỗi phần tử; list: các mục nối tiếp nhau
		std::vector<std::uint32_t> Offsets; // chỉ list: Count + 1 vị trí trong Values
	};

	struct PlyElement {
		std::string Name;
		size_t Count = 0;
		std::vector<PlyProperty> Properties;

		const PlyProperty* Find(std::string_view name) const {
			const auto found = std::ranges::find(Properties, name, &PlyProperty::Name);
			return found == Properties.end() ? nullptr : &*found;
		}
	};

	struct PlyDocument {
		PlyFormat Format = PlyFormat::Ascii;
		std::vector<std::string> Comments; // phần sau "comment"
		std::vector<PlyElement> Elements;
		std::vector<std::string> Warnings;
	};
}
