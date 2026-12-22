#include <Model/Gltf/GltfAccessorReader.hpp>
#include <Model/Gltf/GltfError.hpp>
#include <Model/Gltf/GltfMeshReader.hpp>
#include <Systems/Renderer/Components/MeshTangentGenerator.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <numeric>
#include <utility>
#include <vector>

namespace Model {
	namespace {
		using Indices = std::vector<unsigned int>;

		float FiniteOr(float value, float fallback) { return std::isfinite(value) ? value : fallback; }

		// Vector dài 1, hoặc fallback khi vector bằng 0, NaN hay vô cực.
		glm::vec3 NormalizeOr(const glm::vec3& vector, const glm::vec3& fallback) {
			// Chia cho thành phần lớn nhất trước, để bình phương không tràn hay về 0.
			const float largest = std::max({ std::fabs(vector.x), std::fabs(vector.y), std::fabs(vector.z) });
			if (!(largest > 0.0f) || !std::isfinite(largest) || std::isnan(vector.x + vector.y + vector.z)) return fallback;
			return glm::normalize(vector / largest);
		}

		// Các tam giác của primitive, theo đúng thứ tự đỉnh trong đặc tả. Phần thừa không đủ một tam giác bị bỏ.
		Indices ToTriangleList(const Indices& source, GltfPrimitiveMode mode) {
			Indices result;
			if (source.size() < 3) return result;
			switch (mode) {
			case GltfPrimitiveMode::Triangles:
				result.assign(source.begin(), source.end() - static_cast<std::ptrdiff_t>(source.size() % 3));
				break;
			case GltfPrimitiveMode::TriangleStrip:
				result.reserve((source.size() - 2) * 3);
				for (size_t i = 0; i + 2 < source.size(); ++i) {
					const size_t odd = i % 2;
					result.insert(result.end(), { source[i], source[i + 1 + odd], source[i + 2 - odd] });
				}
				break;
			case GltfPrimitiveMode::TriangleFan:
				result.reserve((source.size() - 2) * 3);
				for (size_t i = 0; i + 2 < source.size(); ++i) result.insert(result.end(), { source[i + 1], source[i + 2], source[0] });
				break;
			default: // điểm và đường
				break;
			}
			return result;
		}

		// Đọc một thuộc tính của các đỉnh; rỗng khi primitive không có nó.
		std::vector<float> ReadAttribute(const GltfDocument& document, const GltfPrimitive& primitive, const char* name, GltfAccessorType type, size_t vertexCount) {
			const auto attribute = primitive.Attributes.find(name);
			if (attribute == primitive.Attributes.end()) return {};
			const uint64_t count = document.Accessors[static_cast<size_t>(attribute->second)].Count;
			if (count != vertexCount) throw GltfError(std::format("{} has {} elements, POSITION has {}", name, count, vertexCount));
			return GltfAccessorReader(document).ReadFloats(attribute->second, type);
		}

		void ReadNormals(const std::vector<float>& values, CoreEngine::MeshData& mesh) {
			for (size_t i = 0; i < values.size(); i += 3) mesh.Normals.push_back(NormalizeOr({ values[i], values[i + 1], values[i + 2] }, { 0.0f, 0.0f, 1.0f }));
		}

		// Một tangent hỏng thì bỏ hết: MeshTangentGenerator tính lại cho cả mesh.
		void ReadTangents(const std::vector<float>& values, CoreEngine::MeshData& mesh) {
			for (size_t i = 0; i < values.size(); i += 4) {
				const glm::vec3 direction = NormalizeOr({ values[i], values[i + 1], values[i + 2] }, glm::vec3(0.0f));
				if (direction == glm::vec3(0.0f)) {
					mesh.Tangents.clear();
					return;
				}
				mesh.Tangents.emplace_back(direction, values[i + 3] < 0.0f ? -1.0f : 1.0f);
			}
		}

		void ReadColors(const GltfDocument& document, const GltfPrimitive& primitive, size_t vertexCount, CoreEngine::MeshData& mesh) {
			const auto attribute = primitive.Attributes.find("COLOR_0");
			if (attribute == primitive.Attributes.end()) return;
			const bool hasAlpha = document.Accessors[static_cast<size_t>(attribute->second)].Type != GltfAccessorType::Vec3;
			const std::vector<float> values = ReadAttribute(document, primitive, "COLOR_0", hasAlpha ? GltfAccessorType::Vec4 : GltfAccessorType::Vec3, vertexCount);
			const size_t stride = hasAlpha ? 4 : 3;
			for (size_t i = 0; i < values.size(); i += stride) {
				mesh.Colors.emplace_back(FiniteOr(values[i], 0.0f), FiniteOr(values[i + 1], 0.0f), FiniteOr(values[i + 2], 0.0f), hasAlpha ? FiniteOr(values[i + 3], 1.0f) : 1.0f);
			}
		}

		// Giữ các phần tử của values theo thứ tự của vertices.
		template <typename T>
		void KeepVertices(std::vector<T>& values, const Indices& vertices) {
			if (values.empty()) return;
			std::vector<T> kept;
			kept.reserve(vertices.size());
			for (const unsigned int vertex : vertices) kept.push_back(values[vertex]);
			values = std::move(kept);
		}

		void KeepVertices(CoreEngine::MeshData& mesh, const Indices& vertices) {
			KeepVertices(mesh.Positions, vertices);
			KeepVertices(mesh.TextureCoordinates, vertices);
			KeepVertices(mesh.Colors, vertices);
			KeepVertices(mesh.Normals, vertices);
			KeepVertices(mesh.Tangents, vertices);
		}

		// Đỉnh không tam giác nào dùng làm khung bao rộng hơn phần được vẽ.
		void RemoveUnusedVertices(CoreEngine::MeshData& mesh) {
			constexpr unsigned int Unused = std::numeric_limits<unsigned int>::max();
			Indices newIndices(mesh.Positions.size(), Unused);
			for (const unsigned int index : mesh.Indices) newIndices[index] = 0;
			Indices used;
			for (size_t i = 0; i < newIndices.size(); ++i) {
				if (newIndices[i] == Unused) continue;
				newIndices[i] = static_cast<unsigned int>(used.size());
				used.push_back(static_cast<unsigned int>(i));
			}
			if (used.size() == mesh.Positions.size()) return;
			KeepVertices(mesh, used);
			for (unsigned int& index : mesh.Indices) index = newIndices[index];
		}

		// Đặc tả: mesh không có normal được chiếu sáng phẳng, nên mỗi tam giác có ba đỉnh riêng.
		void MakeFlatNormals(CoreEngine::MeshData& mesh) {
			KeepVertices(mesh, Indices(mesh.Indices));
			std::iota(mesh.Indices.begin(), mesh.Indices.end(), 0u);
			mesh.Normals.clear();
			mesh.Normals.reserve(mesh.Positions.size());
			for (size_t i = 0; i < mesh.Positions.size(); i += 3) {
				const glm::vec3 first = NormalizeOr(mesh.Positions[i + 1] - mesh.Positions[i], glm::vec3(0.0f));
				const glm::vec3 second = NormalizeOr(mesh.Positions[i + 2] - mesh.Positions[i], glm::vec3(0.0f));
				mesh.Normals.insert(mesh.Normals.end(), 3, NormalizeOr(glm::cross(first, second), { 0.0f, 0.0f, 1.0f }));
			}
		}

		void Transform(CoreEngine::MeshData& mesh, const glm::mat4& transform) {
			const glm::mat3 linear(transform);
			const bool mirrored = glm::determinant(linear) < 0.0f;
			// Ma trận phụ hợp là det * nghịch đảo chuyển vị, và có cả khi một trục bị ép về 0.
			const glm::mat3 cofactor(glm::cross(linear[1], linear[2]), glm::cross(linear[2], linear[0]), glm::cross(linear[0], linear[1]));
			const glm::mat3 normalMatrix = mirrored ? -cofactor : cofactor;
			for (glm::vec3& position : mesh.Positions) position = glm::vec3(transform * glm::vec4(position, 1.0f));
			for (glm::vec3& normal : mesh.Normals) normal = NormalizeOr(normalMatrix * normal, { 0.0f, 0.0f, 1.0f });
			for (glm::vec4& tangent : mesh.Tangents) {
				tangent = glm::vec4(NormalizeOr(linear * glm::vec3(tangent), { 1.0f, 0.0f, 0.0f }), mirrored ? -tangent.w : tangent.w);
			}
			// Phép lật đổi mặt trước thành mặt sau: đảo thứ tự đỉnh để giữ mặt trước.
			if (mirrored) {
				for (size_t i = 0; i + 2 < mesh.Indices.size(); i += 3) std::swap(mesh.Indices[i], mesh.Indices[i + 2]);
			}
		}
	}

	CoreEngine::MeshData GltfMeshReader::Read(const GltfDocument& document, const GltfPrimitive& primitive, const glm::mat4& transform) {
		CoreEngine::MeshData mesh;
		const auto position = primitive.Attributes.find("POSITION");
		if (position == primitive.Attributes.end() || primitive.Mode < GltfPrimitiveMode::Triangles) return mesh;

		const GltfAccessorReader reader(document);
		const std::vector<float> positions = reader.ReadFloats(position->second, GltfAccessorType::Vec3);
		const size_t vertexCount = positions.size() / 3;
		Indices indices;
		if (primitive.Indices >= 0) {
			indices = reader.ReadIndices(primitive.Indices);
			const unsigned int largest = *std::max_element(indices.begin(), indices.end());
			if (largest >= vertexCount) throw GltfError(std::format("accessors[{}]: index {} is out of range, there are {} vertices", primitive.Indices, largest, vertexCount));
		}
		else {
			indices.resize(vertexCount);
			std::iota(indices.begin(), indices.end(), 0u);
		}
		mesh.Indices = ToTriangleList(indices, primitive.Mode);
		if (mesh.Indices.empty()) return mesh;

		mesh.Positions.reserve(vertexCount);
		for (size_t i = 0; i < positions.size(); i += 3) {
			mesh.Positions.emplace_back(positions[i], positions[i + 1], positions[i + 2]);
			if (!std::isfinite(positions[i]) || !std::isfinite(positions[i + 1]) || !std::isfinite(positions[i + 2])) {
				throw GltfError(std::format("accessors[{}]: the position of vertex {} is not a finite number", position->second, i / 3));
			}
		}
		const std::vector<float> coordinates = ReadAttribute(document, primitive, "TEXCOORD_0", GltfAccessorType::Vec2, vertexCount);
		// glTF đặt gốc ảnh ở trên-trái; OpenglTexture lật ảnh khi nạp nên gốc của engine ở dưới-trái.
		for (size_t i = 0; i < coordinates.size(); i += 2) mesh.TextureCoordinates.emplace_back(FiniteOr(coordinates[i], 0.0f), 1.0f - FiniteOr(coordinates[i + 1], 0.0f));
		ReadColors(document, primitive, vertexCount, mesh);
		ReadNormals(ReadAttribute(document, primitive, "NORMAL", GltfAccessorType::Vec3, vertexCount), mesh);
		// Đặc tả: tangent của file chỉ có nghĩa cùng với normal của file.
		if (!mesh.Normals.empty()) ReadTangents(ReadAttribute(document, primitive, "TANGENT", GltfAccessorType::Vec4, vertexCount), mesh);

		if (mesh.Normals.empty()) MakeFlatNormals(mesh);
		else RemoveUnusedVertices(mesh);
		if (transform != glm::mat4(1.0f)) Transform(mesh, transform);
		// Tính cả khi vật liệu không có normal map: Editor có thể gán sau. Mesh thiếu UV thì không có tangent.
		if (mesh.Tangents.empty()) CoreEngine::MeshTangentGenerator::Generate(mesh);
		return mesh;
	}
}
