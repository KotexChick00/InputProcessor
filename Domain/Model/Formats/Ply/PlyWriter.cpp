#include <Model/Formats/Ply/PlyError.hpp>
#include <Model/Formats/Ply/PlyWriter.hpp>

#include <bit>
#include <cstdint>

namespace Model {
	namespace {
		const char* TypeName(PlyType type) {
			switch (type) {
			case PlyType::Int8:    return "char";
			case PlyType::Uint8:   return "uchar";
			case PlyType::Int16:   return "short";
			case PlyType::Uint16:  return "ushort";
			case PlyType::Int32:   return "int";
			case PlyType::Uint32:  return "uint";
			case PlyType::Float32: return "float";
			case PlyType::Float64: return "double";
			}
			return "float";
		}

		void AddBytes(std::vector<std::byte>& bytes, std::uint64_t value, size_t count) {
			for (size_t i = 0; i < count; ++i) bytes.push_back(static_cast<std::byte>((value >> (8 * i)) & 0xFF));
		}

		void AddValue(std::vector<std::byte>& bytes, PlyType type, double value) {
			std::uint64_t bits = 0;
			if (type == PlyType::Float32) {
				bits = std::bit_cast<std::uint32_t>(static_cast<float>(value));
			} else if (type == PlyType::Float64) {
				bits = std::bit_cast<std::uint64_t>(value);
			} else {
				bits = static_cast<std::uint64_t>(static_cast<std::int64_t>(value));
			}
			AddBytes(bytes, bits, PlyTypeSize(type));
		}

		void CheckSizes(const PlyElement& element, const PlyProperty& property) {
			const bool isFull = property.CountType
				? property.Offsets.size() == element.Count + 1 && property.Offsets.back() <= property.Values.size()
				: property.Values.size() == element.Count;
			if (!isFull) throw PlyError("property '" + property.Name + "' does not have a value for every element");
		}
	}

	std::vector<std::byte> PlyWriter::Write(const PlyDocument& document) {
		std::string header = "ply\nformat binary_little_endian 1.0\n";
		for (const std::string& comment : document.Comments) header += "comment " + comment + "\n";
		size_t dataSize = 0;
		for (const PlyElement& element : document.Elements) {
			header += "element " + element.Name + " " + std::to_string(element.Count) + "\n";
			for (const PlyProperty& property : element.Properties) {
				CheckSizes(element, property);
				if (property.CountType) {
					const size_t items = property.Offsets.back() - property.Offsets.front();
					dataSize += element.Count * PlyTypeSize(*property.CountType) + items * PlyTypeSize(property.Type);
				} else {
					dataSize += element.Count * PlyTypeSize(property.Type);
				}
				header += "property ";
				if (property.CountType) header += std::string("list ") + TypeName(*property.CountType) + " ";
				header += std::string(TypeName(property.Type)) + " " + property.Name + "\n";
			}
		}
		header += "end_header\n";

		std::vector<std::byte> bytes;
		bytes.reserve(header.size() + dataSize);
		for (const char character : header) bytes.push_back(static_cast<std::byte>(character));
		for (const PlyElement& element : document.Elements) {
			for (size_t item = 0; item < element.Count; ++item) {
				for (const PlyProperty& property : element.Properties) {
					if (!property.CountType) {
						AddValue(bytes, property.Type, property.Values[item]);
						continue;
					}
					const std::uint32_t first = property.Offsets[item];
					const std::uint32_t last = property.Offsets[item + 1];
					const size_t size = PlyTypeSize(*property.CountType);
					// Kiểu đếm có dấu chỉ dùng được một nửa khoảng; exporter chỉ ghi uchar.
					if (last < first || (size < 4 && last - first >= (1ULL << (8 * size)))) {
						throw PlyError("a list of property '" + property.Name + "' is too long");
					}
					AddBytes(bytes, last - first, size);
					for (std::uint32_t i = first; i < last; ++i) AddValue(bytes, property.Type, property.Values[i]);
				}
			}
		}
		return bytes;
	}
}
