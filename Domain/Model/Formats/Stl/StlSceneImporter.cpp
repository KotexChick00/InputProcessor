#include <Logger/Logger.hpp>
#include <Model/Formats/Stl/StlError.hpp>
#include <Model/Formats/Stl/StlReader.hpp>
#include <Model/Formats/Stl/StlSceneImporter.hpp>
#include <Model/Utf8Path.hpp>

#include <cmath>
#include <cstring>
#include <format>
#include <fstream>
#include <optional>
#include <string_view>

namespace Model {
	namespace {
		std::vector<std::byte> ReadBytes(const std::filesystem::path& path) {
			std::ifstream stream(path, std::ios::binary | std::ios::ate);
			const std::streamoff size = stream ? static_cast<std::streamoff>(stream.tellg()) : -1;
			if (size < 0) throw StlError("the file can't be opened");
			std::vector<std::byte> bytes(static_cast<size_t>(size));
			stream.seekg(0);
			stream.read(reinterpret_cast<char*>(bytes.data()), size);
			if (!stream) throw StlError("the file can't be read");
			return bytes;
		}

		bool IsFinite(const glm::vec3& value) {
			return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
		}

		bool IsFinite(const StlTriangle& triangle) {
			return IsFinite(triangle.Vertices[0]) && IsFinite(triangle.Vertices[1]) && IsFinite(triangle.Vertices[2]);
		}

		// Normal của file khi dùng được, không thì theo thứ tự đỉnh, tam giác suy biến thì (0, 0, 1).
		glm::vec3 FacetNormal(const StlTriangle& triangle) {
			const auto& vertices = triangle.Vertices;
			const glm::vec3 candidates[] = { triangle.Normal,
				glm::cross(vertices[1] - vertices[0], vertices[2] - vertices[0]) };
			for (const glm::vec3& candidate : candidates) {
				// Tính bằng double: bình phương của số float rất nhỏ hoặc rất lớn ra 0 hoặc vô hạn.
				const glm::dvec3 wide(candidate);
				const double length = glm::length(wide);
				if (std::isfinite(length) && length > 0.0) return glm::vec3(wide / length);
			}
			return { 0.0f, 0.0f, 1.0f };
		}

		// Màu 5 bit mỗi kênh của hai byte thuộc tính; low là kênh ở bit 0-4.
		CoreEngine::ColorRGBA FacetColor(std::uint16_t attribute, bool isRedLow) {
			const float low = static_cast<float>(attribute & 31) / 31.0f;
			const float green = static_cast<float>((attribute >> 5) & 31) / 31.0f;
			const float high = static_cast<float>((attribute >> 10) & 31) / 31.0f;
			return isRedLow ? CoreEngine::ColorRGBA(low, green, high) : CoreEngine::ColorRGBA(high, green, low);
		}

		// Những gì header của file binary nói.
		struct Header {
			std::optional<CoreEngine::ColorRGBA> Color; // "COLOR=" của Materialise: màu chung của file
			bool HasMaterial = false;
			bool IsMillimeter = false; // của StlSceneExporter
			bool IsZUp = false;
		};

		Header ReadHeader(std::string_view text) {
			Header header;
			if (text.starts_with("InputProcessor binary STL")) {
				header.IsMillimeter = text.find("unit=mm") != std::string_view::npos;
				header.IsZUp = text.find("up=Z") != std::string_view::npos;
			}
			const size_t color = text.find("COLOR=");
			if (color != std::string_view::npos && color + 10 <= text.size()) {
				const auto channel = [&](size_t i) {
					return static_cast<float>(static_cast<unsigned char>(text[color + 6 + i])) / 255.0f;
				};
				header.Color = CoreEngine::ColorRGBA(channel(0), channel(1), channel(2));
			}
			header.HasMaterial = text.find("MATERIAL=") != std::string_view::npos;
			return header;
		}

		// Màu riêng của một tam giác: Materialise đánh dấu bằng bit 15 = 0, VisCAM/SolidView bằng bit 15 = 1.
		std::optional<CoreEngine::ColorRGBA> OwnColor(const StlTriangle& triangle, const Header& header) {
			const bool isFlagged = (triangle.Attribute & 0x8000) != 0;
			if (isFlagged == header.Color.has_value()) return std::nullopt;
			return FacetColor(triangle.Attribute, header.Color.has_value());
		}

		class SceneBuilder {
		public:
			SceneBuilder(const StlDocument& document, size_t maxEntities)
				: mDocument(document)
				, mMaxEntities(maxEntities)
				, mHeader(ReadHeader(document.Header))
				, mResult(std::make_unique<ImportedScene>()) {}

			std::unique_ptr<ImportedScene> Build() {
				for (const std::string& warning : mDocument.Warnings) mResult->Warn(warning);
				if (mHeader.HasMaterial) mResult->Warn("the MATERIAL= of the header is not read");

				const std::vector<Solid> solids = UsableSolids();
				if (solids.empty()) throw StlError("it has no usable triangles");

				for (const Solid& solid : solids) {
					for (const StlTriangle* triangle : solid.Triangles) {
						mHasColors = mHasColors || (mDocument.IsBinary && OwnColor(*triangle, mHeader).has_value());
					}
				}

				// Mỗi node con giữ một mesh, thêm node gốc.
				const size_t entityCount = solids.size() + 1;
				if (solids.size() == 1) {
					AddNode(solids.front().Name, -1).Meshes.push_back(BuildMesh(solids));
				} else if (entityCount > mMaxEntities) {
					mResult->Warn(
						std::format(
							"it needs {} entities (limit {}), so it is merged into one node", entityCount, mMaxEntities
						)
					);
					AddNode("", -1).Meshes.push_back(BuildMesh(solids));
					mResult->Flattened = true;
				} else {
					AddNode("", -1);
					for (const Solid& solid : solids) {
						AddNode(solid.Name, 0).Meshes.push_back(BuildMesh({ solid }));
					}
				}
				return std::move(mResult);
			}

		private:
			// Một solid với các tam giác dùng được của nó.
			struct Solid {
				std::string Name;
				std::vector<const StlTriangle*> Triangles;
			};

			std::vector<Solid> UsableSolids() {
				std::vector<Solid> solids;
				size_t skipped = 0;
				for (size_t i = 0; i < mDocument.Solids.size(); ++i) {
					const StlSolid& source = mDocument.Solids[i];
					Solid solid{ NameToUtf8(source.Name), {} };
					if (solid.Name.empty() && mDocument.Solids.size() > 1) solid.Name = std::format("solid {}", i + 1);
					for (const StlTriangle& triangle : source.Triangles) {
						if (IsFinite(triangle)) solid.Triangles.push_back(&triangle);
						else ++skipped;
					}
					if (solid.Triangles.empty()) {
						mResult->Warn("solid '" + solid.Name + "' has no usable triangles and is skipped");
					} else {
						solids.push_back(std::move(solid));
					}
				}
				if (skipped > 0) {
					mResult->Warn(
						std::format("{} triangle(s) with a coordinate that is not a number are skipped", skipped)
					);
				}
				return solids;
			}

			ImportedNode& AddNode(const std::string& name, int parent) {
				ImportedNode& node = mResult->Nodes.emplace_back();
				node.Name = name;
				node.Parent = parent;
				return node;
			}

			// Toạ độ trong file thành toạ độ của engine (mét, Y lên).
			glm::vec3 ToEngine(const glm::vec3& value, float scale) const {
				const glm::vec3 turned = mHeader.IsZUp ? glm::vec3(value.x, value.z, -value.y) : value;
				return turned * scale;
			}

			ImportedMesh BuildMesh(const std::vector<Solid>& solids) const {
				ImportedMesh mesh;
				mesh.Name = solids.size() == 1 ? solids.front().Name : "";
				const float scale = mHeader.IsMillimeter ? 0.001f : 1.0f;
				const CoreEngine::ColorRGBA shared = mHeader.Color.value_or(CoreEngine::ColorRGBA(1.0f, 1.0f, 1.0f));
				mesh.HasVertexColors = mHasColors;
				if (!mHasColors) mesh.Material.BaseColor = glm::vec4(shared.Red, shared.Green, shared.Blue, 1.0f);

				for (const Solid& solid : solids) {
					for (const StlTriangle* triangle : solid.Triangles) {
						const glm::vec3 normal = ToEngine(FacetNormal(*triangle), 1.0f);
						const CoreEngine::ColorRGBA color = OwnColor(*triangle, mHeader).value_or(shared);
						for (const glm::vec3& vertex : triangle->Vertices) {
							mesh.Data.Indices.push_back(static_cast<unsigned int>(mesh.Data.Positions.size()));
							mesh.Data.Positions.push_back(ToEngine(vertex, scale));
							mesh.Data.Normals.push_back(normal);
							if (mHasColors) mesh.Data.Colors.push_back(color);
						}
					}
				}
				return mesh;
			}

			const StlDocument& mDocument;
			size_t mMaxEntities;
			Header mHeader;
			bool mHasColors = false;
			std::unique_ptr<ImportedScene> mResult;
		};
	}

	std::unique_ptr<ImportedScene> StlSceneImporter::ImportScene(const char* file, size_t maxEntities) {
		try {
			const std::vector<std::byte> bytes = ReadBytes(PathFromUtf8(file));
			const StlDocument document = StlReader::Read(bytes);
			auto result = SceneBuilder(document, maxEntities).Build();
			for (const std::string& warning : result->Warnings) {
				IP_ENGINE_WARN("StlSceneImporter::ImportScene: '{}': {}", file, warning);
			}
			IP_ENGINE_DEBUG(
				"StlSceneImporter::ImportScene: Read {} nodes, {} meshes from '{}'",
				result->Nodes.size(),
				result->CountMeshes(),
				file
			);
			return result;
		}
		// StlError: file sai. Ngoại lệ khác: hết bộ nhớ, hoặc hệ thống file từ chối đường dẫn.
		catch (const std::exception& error) {
			IP_ENGINE_ERROR("StlSceneImporter::ImportScene: Failed to load model '{}': {}", file, error.what());
			return nullptr;
		}
	}
}
