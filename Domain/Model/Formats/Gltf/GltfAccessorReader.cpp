#include <Model/Formats/Gltf/GltfAccessorReader.hpp>
#include <Model/Formats/Gltf/GltfError.hpp>

#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <limits>
#include <string>
#include <string_view>
#include <type_traits>

namespace Model {
	namespace {
		// Accessor không có bufferView không tốn byte nào trong file, nên phải chặn để file nhỏ không đòi hàng GB bộ nhớ.
		constexpr uint64_t MaxElementsWithoutData = 1u << 24;

		constexpr std::array<std::string_view, 7> TypeNames{ "SCALAR", "VEC2", "VEC3", "VEC4", "MAT2", "MAT3", "MAT4" };

		// Các phần tử của một accessor trong buffer; phần tử thứ i bắt đầu ở Bytes[i * Stride].
		struct Elements {
			std::span<const unsigned char> Bytes;
			size_t Stride = 0;
		};

		// Kiểm rằng count phần tử nằm trọn trong bytes. Không nhân count với stride: tích có thể tràn thành số nhỏ.
		Elements FindElements(std::span<const unsigned char> bytes, uint64_t byteOffset, uint64_t count, uint64_t elementSize, uint64_t byteStride,
			const std::string& name) {
			const uint64_t stride = byteStride == 0 ? elementSize : byteStride;
			if (stride < elementSize) throw GltfError(std::format("{}: byteStride {} is smaller than an element ({} bytes)", name, stride, elementSize));
			const uint64_t available = byteOffset <= bytes.size() ? bytes.size() - byteOffset : 0;
			if (elementSize > available || count - 1 > (available - elementSize) / stride) {
				throw GltfError(std::format("{}: its {} elements reach past the end of the bufferView", name, count));
			}
			return { bytes.subspan(static_cast<size_t>(byteOffset)), static_cast<size_t>(stride) };
		}

		// Gọi use với một giá trị thuộc kiểu C++ ứng với type.
		template <typename TUse>
		void WithComponentType(GltfComponentType type, TUse use) {
			switch (type) {
			case GltfComponentType::Byte: return use(int8_t{});
			case GltfComponentType::UnsignedByte: return use(uint8_t{});
			case GltfComponentType::Short: return use(int16_t{});
			case GltfComponentType::UnsignedShort: return use(uint16_t{});
			case GltfComponentType::UnsignedInt: return use(uint32_t{});
			case GltfComponentType::Float: return use(float{});
			}
		}

		// Đọc componentCount thành phần của mỗi phần tử; store(phần tử, thành phần, giá trị). Dùng memcpy vì offset trong file
		// có thể không canh hàng.
		template <typename TStore>
		void ReadElements(const Elements& elements, GltfComponentType type, size_t count, size_t componentCount, TStore store) {
			WithComponentType(type, [&]<typename TStored>(TStored value) {
				for (size_t i = 0; i < count; ++i) {
					const unsigned char* element = elements.Bytes.data() + i * elements.Stride;
					for (size_t component = 0; component < componentCount; ++component) {
						std::memcpy(&value, element + component * sizeof(TStored), sizeof(TStored));
						store(i, component, value);
					}
				}
			});
		}

		// Số nguyên normalized biểu diễn [0, 1] hoặc [-1, 1]; giá trị âm nhất của kiểu có dấu cũng là -1.
		template <typename TStored>
		float ToFloat(TStored value, bool normalized) {
			if constexpr (std::is_integral_v<TStored>) {
				if (normalized) return std::max(static_cast<float>(value) / static_cast<float>(std::numeric_limits<TStored>::max()), -1.0f);
			}
			return static_cast<float>(value);
		}

		bool IsUnsignedInteger(GltfComponentType type) {
			return type == GltfComponentType::UnsignedByte || type == GltfComponentType::UnsignedShort || type == GltfComponentType::UnsignedInt;
		}

		// Đọc accessor gồm cả phần sparse vào mảng TValue; convert đổi giá trị trong file thành TValue.
		template <typename TValue, typename TConvert>
		std::vector<TValue> ReadValues(const GltfAccessorReader& reader, const GltfDocument& document, int index, TConvert convert) {
			const GltfAccessor& accessor = document.Accessors[static_cast<size_t>(index)];
			const std::string name = std::format("accessors[{}]", index);
			if (accessor.Count == 0) throw GltfError(name + ": it has no elements");
			const auto componentCount = static_cast<size_t>(GltfAccessorReader::GetComponentCount(accessor.Type));
			const uint64_t elementSize = componentCount * static_cast<uint64_t>(GltfAccessorReader::GetComponentSize(accessor.ComponentType));

			// Kiểm hết trước khi cấp phát: Count của file hỏng có thể rất lớn.
			Elements elements;
			if (accessor.BufferView >= 0) {
				const uint64_t stride = document.BufferViews[static_cast<size_t>(accessor.BufferView)].ByteStride;
				elements = FindElements(reader.ReadBytes(accessor.BufferView), accessor.ByteOffset, accessor.Count, elementSize, stride, name);
			}
			else if (accessor.Count > MaxElementsWithoutData) {
				throw GltfError(std::format("{}: it asks for {} elements without data", name, accessor.Count));
			}
			const auto count = static_cast<size_t>(accessor.Count);
			std::vector<TValue> result(count * componentCount);
			const auto store = [&](size_t element, size_t component, auto value) { result[element * componentCount + component] = convert(value); };
			if (accessor.BufferView >= 0) ReadElements(elements, accessor.ComponentType, count, componentCount, store);
			if (!accessor.Sparse || accessor.Sparse->Count == 0) return result;

			const GltfSparse& sparse = *accessor.Sparse;
			if (sparse.Count > accessor.Count) throw GltfError(name + ".sparse: it replaces more elements than there are");
			if (!IsUnsignedInteger(sparse.IndicesType)) throw GltfError(name + ".sparse: its indices are not unsigned integers");
			const auto sparseCount = static_cast<size_t>(sparse.Count);
			const Elements indices = FindElements(reader.ReadBytes(sparse.IndicesBufferView), sparse.IndicesByteOffset, sparse.Count,
				static_cast<uint64_t>(GltfAccessorReader::GetComponentSize(sparse.IndicesType)), 0, name + ".sparse.indices");
			const Elements values = FindElements(reader.ReadBytes(sparse.ValuesBufferView), sparse.ValuesByteOffset, sparse.Count, elementSize, 0,
				name + ".sparse.values");
			std::vector<uint32_t> targets(sparseCount);
			ReadElements(indices, sparse.IndicesType, sparseCount, 1, [&](size_t i, size_t, auto value) {
				if constexpr (std::is_unsigned_v<decltype(value)>) targets[i] = value; // các kiểu khác đã bị từ chối ở trên
			});
			for (size_t i = 0; i < sparseCount; ++i) {
				if (targets[i] >= count || (i > 0 && targets[i] <= targets[i - 1])) {
					throw GltfError(std::format("{}.sparse: index {} is out of range or not in increasing order", name, targets[i]));
				}
			}
			ReadElements(values, accessor.ComponentType, sparseCount, componentCount, [&](size_t i, size_t component, auto value) { store(targets[i], component, value); });
			return result;
		}
	}

	std::vector<float> GltfAccessorReader::ReadFloats(int accessor, GltfAccessorType expected) const {
		const GltfAccessor& source = mDocument.Accessors[static_cast<size_t>(accessor)];
		if (source.Type != expected) {
			throw GltfError(std::format("accessors[{}]: it is {}, {} is needed", accessor, TypeNames[static_cast<size_t>(source.Type)], TypeNames[static_cast<size_t>(expected)]));
		}
		return ReadValues<float>(*this, mDocument, accessor, [normalized = source.Normalized](auto value) { return ToFloat(value, normalized); });
	}

	std::vector<glm::mat4> GltfAccessorReader::ReadMatrices(int accessor) const {
		const GltfAccessor& source = mDocument.Accessors[static_cast<size_t>(accessor)];
		if (source.Type != GltfAccessorType::Mat4 || source.ComponentType != GltfComponentType::Float) {
			throw GltfError(std::format("accessors[{}]: matrices must be floats of type MAT4", accessor));
		}
		// Cột của MAT4 số thực không có phần đệm, nên đọc như 16 số liền nhau.
		const std::vector<float> values = ReadValues<float>(*this, mDocument, accessor, [](auto value) {
			return ToFloat(value, false);
		});
		std::vector<glm::mat4> matrices(values.size() / 16);
		for (size_t i = 0; i < matrices.size(); ++i) matrices[i] = glm::make_mat4(values.data() + i * 16);
		return matrices;
	}

	std::vector<unsigned int> GltfAccessorReader::ReadIndices(int accessor) const {
		const GltfAccessor& source = mDocument.Accessors[static_cast<size_t>(accessor)];
		if (source.Type != GltfAccessorType::Scalar || source.Normalized || !IsUnsignedInteger(source.ComponentType)) {
			throw GltfError(std::format("accessors[{}]: triangle indices must be unsigned integers of type SCALAR", accessor));
		}
		return ReadValues<unsigned int>(*this, mDocument, accessor, [](auto value) { return static_cast<unsigned int>(value); });
	}

	std::span<const unsigned char> GltfAccessorReader::ReadBytes(int bufferView) const {
		const GltfBufferView& view = mDocument.BufferViews[static_cast<size_t>(bufferView)];
		const std::vector<unsigned char>& data = mDocument.Buffers[static_cast<size_t>(view.Buffer)].Data;
		if (view.ByteOffset > data.size() || view.ByteLength > data.size() - view.ByteOffset) {
			throw GltfError(std::format("bufferViews[{}]: its buffer has no data there", bufferView));
		}
		return std::span(data).subspan(static_cast<size_t>(view.ByteOffset), static_cast<size_t>(view.ByteLength));
	}

	int GltfAccessorReader::GetComponentCount(GltfAccessorType type) {
		constexpr std::array<int, 7> Counts{ 1, 2, 3, 4, 4, 9, 16 };
		return Counts[static_cast<size_t>(type)];
	}

	int GltfAccessorReader::GetComponentSize(GltfComponentType type) {
		int size = 0;
		WithComponentType(type, [&]<typename TStored>(TStored) { size = static_cast<int>(sizeof(TStored)); });
		return size;
	}
}
