#include <Logger/Logger.hpp>
#include <Model/Formats/MeshWarnings.hpp>
#include <Model/Formats/Obj/ObjError.hpp>
#include <Model/Formats/Obj/ObjMaterialBuilder.hpp>
#include <Model/Formats/Obj/ObjReader.hpp>
#include <Model/Formats/Obj/ObjSceneImporter.hpp>
#include <Model/Formats/Obj/ObjText.hpp>
#include <Model/Formats/PolygonTriangulator.hpp>
#include <Model/Formats/ReadFileBytes.hpp>
#include <Model/Utf8Path.hpp>
#include <Systems/Renderer/Components/MeshTangentGenerator.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <optional>
#include <unordered_map>

namespace Model {
	namespace {
		// Các mặt của một mesh: cùng node, cùng vật liệu.
		struct MeshFaces {
			std::uint32_t Material = 0;
			std::vector<const ObjFace*> Faces;
		};

		// Đỉnh, UV, rồi normal của một góc: "vn" (số cuối là 0) hoặc nhóm làm mượt (là 1). Góc trùng khóa dùng chung đỉnh.
		using VertexKey = std::array<std::uint32_t, 4>;

		struct VertexKeyHash {
			size_t operator()(const VertexKey& key) const {
				std::uint64_t hash = 14695981039346656037ULL; // FNV-1a
				for (const std::uint32_t value : key) hash = (hash ^ value) * 1099511628211ULL;
				return static_cast<size_t>(hash);
			}
		};

		// Rỗng khi value dài 0 hoặc không hữu hạn.
		std::optional<glm::vec3> Normalized(const glm::dvec3& value) {
			const double length = glm::length(value);
			if (!(std::isfinite(length) && length > 0.0)) return std::nullopt;
			return glm::vec3(value / length);
		}

		std::uint64_t SmoothingKey(const ObjCorner& corner, const ObjFace& face) {
			return (static_cast<std::uint64_t>(corner.Position) << 32) | face.Smoothing;
		}

		class SceneBuilder {
		public:
			SceneBuilder(
				const ObjDocument& document,
				const std::filesystem::path& file,
				CoreEngine::BaseResourceManager* resources
			)
				: mDocument(document)
				, mResult(std::make_unique<ImportedScene>())
				, mFileName(PathToUtf8(file.stem()))
				, mMaterials(document, file.parent_path(), mFileName, resources, *mResult) {
				// Chép thẳng: ObjReader đã bỏ câu lặp và giới hạn số câu.
				mResult->Warnings = document.Warnings;
			}

			std::unique_ptr<ImportedScene> Build(size_t maxEntities) {
				BuildNodes(maxEntities);
				mMaterials.AppendWarnings();
				return std::move(mResult);
			}

		private:
			void BuildNodes(size_t maxEntities) {
				const std::vector<const ObjFace*> faces = UsableFaces();
				ImportedNode& root = mResult->Nodes.emplace_back();
				root.Name = mFileName;
				if (faces.empty()) {
					// Chỉ toàn mặt dưới ba đỉnh thì như file không có mặt.
					if (std::ranges::any_of(mDocument.Faces, [](const ObjFace& face) { return face.Count >= 3; })) {
						throw ObjError("it has no usable face");
					}
					mResult->Warn(NoFacesWarning);
					return;
				}
				ReportUnusedVertices();
				SumSmoothNormals(faces);

				// Tên của các node: chỉ số 0 ("chưa đặt") là node gốc.
				const std::vector<std::string>* names = nullptr;
				if (mDocument.HasObjects) names = &mDocument.Objects;
				else if (mDocument.HasGroups) names = &mDocument.Groups;
				if (mDocument.HasObjects && mDocument.HasGroups) mResult->Warn("groups inside objects are not kept");

				size_t nodeCount = names ? names->size() : 1;
				std::vector<std::vector<MeshFaces>> meshes = GroupFaces(faces, nodeCount);
				size_t entityCount = CountEntities(meshes);
				if (nodeCount > 1 && entityCount > maxEntities) {
					mResult->Warn(
						std::format(
							"it needs {} entities (limit {}), so it is merged into one node", entityCount, maxEntities
						)
					);
					mResult->Flattened = true;
					nodeCount = 1;
					meshes = GroupFaces(faces, nodeCount);
					entityCount = CountEntities(meshes);
				}
				// Nhiều vật liệu quá thì một node cũng không đủ chỗ.
				if (entityCount > maxEntities) {
					throw ObjError(
						std::format(
							"it needs {} entities even as one node, and the limit is {}", entityCount, maxEntities
						)
					);
				}

				for (size_t i = 1; i < nodeCount; ++i) {
					ImportedNode& node = mResult->Nodes.emplace_back();
					node.Name = NameToUtf8((*names)[i]);
					node.Parent = 0;
				}
				for (size_t i = 0; i < nodeCount; ++i) {
					for (const MeshFaces& mesh : meshes[i]) mResult->Nodes[i].Meshes.push_back(BuildMesh(mesh));
				}
				if (mHasBadNormal) mResult->Warn("normals that are zero or not a finite number are replaced");
			}

			// Node nhiều mesh cần thêm một node con cho mỗi mesh (xem ModelNodeBuilder).
			static size_t CountEntities(const std::vector<std::vector<MeshFaces>>& meshes) {
				size_t count = meshes.size();
				for (const std::vector<MeshFaces>& node : meshes) {
					if (node.size() > 1) count += node.size();
				}
				return count;
			}

			std::span<const ObjCorner> CornersOf(const ObjFace& face) const {
				return std::span(mDocument.Corners).subspan(face.First, face.Count);
			}

			// Mặt từ 3 đỉnh trở lên mà mọi đỉnh là số hữu hạn.
			std::vector<const ObjFace*> UsableFaces() {
				std::vector<const ObjFace*> faces;
				faces.reserve(mDocument.Faces.size());
				for (const ObjFace& face : mDocument.Faces) {
					if (face.Count < 3) {
						mResult->Warn(ShortFacesWarning);
						continue;
					}
					const bool isFinite = std::ranges::all_of(CornersOf(face), [&](const ObjCorner& corner) {
						const glm::vec3& position = mDocument.Positions[corner.Position];
						return std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z);
					});
					if (isFinite) faces.push_back(&face);
					else mResult->Warn(NonFiniteFacesWarning);
				}
				return faces;
			}

			void ReportUnusedVertices() {
				std::vector<bool> isUsed(mDocument.Positions.size());
				for (const ObjCorner& corner : mDocument.Corners) isUsed[corner.Position] = true;
				if (std::ranges::find(isUsed, false) != isUsed.end()) {
					mResult->Warn(UnusedVerticesWarning);
				}
			}

			// Mesh của từng node, theo thứ tự vật liệu được dùng lần đầu. nodeCount 1: mọi mặt thuộc node gốc.
			std::vector<std::vector<MeshFaces>> GroupFaces(
				const std::vector<const ObjFace*>& faces, size_t nodeCount
			) const {
				std::vector<std::vector<MeshFaces>> nodes(nodeCount);
				std::unordered_map<std::uint64_t, size_t> slots; // (node, vật liệu) -> mesh trong node
				for (const ObjFace* face : faces) {
					std::uint32_t node = 0;
					if (nodeCount > 1) node = mDocument.HasObjects ? face->Object : face->Group;
					const std::uint64_t key = (static_cast<std::uint64_t>(node) << 32) | face->Material;
					const auto [at, isNew] = slots.try_emplace(key, nodes[node].size());
					if (isNew) nodes[node].push_back({ face->Material, {} });
					nodes[node][at->second].Faces.push_back(face);
				}
				return nodes;
			}

			// Tổng vector diện tích của các tam giác chia quạt: hướng là normal của mặt (đúng cả khi lõm), dài theo diện
			// tích.
			glm::dvec3 AreaVector(const ObjFace& face) const {
				const std::span<const ObjCorner> corners = CornersOf(face);
				const glm::dvec3 origin(mDocument.Positions[corners[0].Position]);
				glm::dvec3 sum(0.0);
				for (size_t i = 1; i + 1 < corners.size(); ++i) {
					sum += glm::cross(
						glm::dvec3(mDocument.Positions[corners[i].Position]) - origin,
						glm::dvec3(mDocument.Positions[corners[i + 1].Position]) - origin
					);
				}
				return sum;
			}

			// "vn" của góc, dài 1. Rỗng khi góc không có, hoặc "vn" bằng 0 hay không hữu hạn.
			std::optional<glm::vec3> OwnNormal(const ObjCorner& corner) const {
				if (corner.Normal < 0) return std::nullopt;
				return Normalized(glm::dvec3(mDocument.Normals[static_cast<size_t>(corner.Normal)]));
			}

			// Theo (đỉnh, nhóm làm mượt), chỉ cho các góc cần đến; mọi mặt của nhóm dùng đỉnh đó đều góp vào.
			void SumSmoothNormals(const std::vector<const ObjFace*>& faces) {
				for (const ObjFace* face : faces) {
					if (face->Smoothing == 0) continue;
					for (const ObjCorner& corner : CornersOf(*face)) {
						if (!OwnNormal(corner)) mSmoothed.try_emplace(SmoothingKey(corner, *face), 0.0);
					}
				}
				if (mSmoothed.empty()) return;
				for (const ObjFace* face : faces) {
					if (face->Smoothing == 0) continue;
					const glm::dvec3 area = AreaVector(*face);
					for (const ObjCorner& corner : CornersOf(*face)) {
						const auto found = mSmoothed.find(SmoothingKey(corner, *face));
						if (found != mSmoothed.end()) found->second += area;
					}
				}
			}

			glm::vec2 CoordinatesOf(const ObjCorner& corner) {
				if (corner.Coordinate < 0) return glm::vec2(0.0f);
				const glm::vec2 value = mDocument.Coordinates[static_cast<size_t>(corner.Coordinate)];
				if (std::isfinite(value.x) && std::isfinite(value.y)) return value;
				mResult->Warn("texture coordinates that are not a finite number are read as 0");
				return glm::vec2(std::isfinite(value.x) ? value.x : 0.0f, std::isfinite(value.y) ? value.y : 0.0f);
			}

			ImportedMesh BuildMesh(const MeshFaces& source) {
				ImportedMesh mesh;
				mesh.Name = NameToUtf8(mDocument.Materials[source.Material]);
				mesh.Material = mMaterials.Get(source.Material);
				const bool isPbr = std::holds_alternative<ImportedPbr>(mesh.Material.Shading);
				bool hasCoordinates = false;
				for (const ObjFace* face : source.Faces) {
					for (const ObjCorner& corner : CornersOf(*face)) {
						hasCoordinates = hasCoordinates || corner.Coordinate >= 0;
						mesh.HasVertexColors = mesh.HasVertexColors
							|| (!mDocument.IsColored.empty() && mDocument.IsColored[corner.Position]);
					}
				}

				CoreEngine::MeshData& data = mesh.Data;
				std::unordered_map<VertexKey, std::uint32_t, VertexKeyHash> vertices;
				std::vector<std::uint32_t> indices; // đỉnh của từng góc của một mặt
				std::vector<glm::vec3> positions;
				for (const ObjFace* face : source.Faces) {
					const glm::vec3 flat = Normalized(AreaVector(*face)).value_or(glm::vec3(0.0f, 0.0f, 1.0f));
					indices.clear();
					for (const ObjCorner& corner : CornersOf(*face)) {
						const auto coordinate = static_cast<std::uint32_t>(corner.Coordinate);
						std::optional<glm::vec3> normal = OwnNormal(corner);
						mHasBadNormal = mHasBadNormal || (!normal && corner.Normal >= 0);
						std::optional<VertexKey> key;
						if (normal) {
							key = { corner.Position, coordinate, static_cast<std::uint32_t>(corner.Normal), 0 };
						} else if (face->Smoothing != 0) {
							normal = Normalized(mSmoothed.at(SmoothingKey(corner, *face)));
							if (normal) key = { corner.Position, coordinate, face->Smoothing, 1 };
						}
						const auto next = static_cast<std::uint32_t>(data.Positions.size());
						if (key) {
							const auto [at, isNew] = vertices.try_emplace(*key, next);
							if (!isNew) {
								indices.push_back(at->second);
								continue;
							}
						}
						indices.push_back(next);
						data.Positions.push_back(mDocument.Positions[corner.Position]);
						data.Normals.push_back(normal.value_or(flat));
						if (hasCoordinates) data.TextureCoordinates.push_back(CoordinatesOf(corner));
						if (mesh.HasVertexColors) {
							glm::vec3 color = mDocument.Colors[corner.Position];
							// Màu của file đã mã hóa gamma; PBR chiếu sáng màu tuyến tính.
							if (isPbr) color = glm::pow(color, glm::vec3(2.2f));
							data.Colors.emplace_back(color.r, color.g, color.b);
						}
					}
					AddTriangles(indices, data, positions);
				}
				if (hasCoordinates) CoreEngine::MeshTangentGenerator::Generate(data);
				return mesh;
			}

			// corners: đỉnh của các góc của một mặt. positions là chỗ nháp, dùng lại giữa các mặt.
			void AddTriangles(
				const std::vector<std::uint32_t>& corners, CoreEngine::MeshData& data, std::vector<glm::vec3>& positions
			) {
				if (corners.size() == 3) {
					data.Indices.insert(data.Indices.end(), corners.begin(), corners.end());
					return;
				}
				positions.clear();
				for (const std::uint32_t vertex : corners) positions.push_back(data.Positions[vertex]);
				bool isTooLarge = false;
				for (const std::array<std::uint32_t, 3>& triangle : TriangulatePolygon(positions, &isTooLarge)) {
					for (const std::uint32_t corner : triangle) data.Indices.push_back(corners[corner]);
				}
				if (isTooLarge) {
					mResult->Warn(FanSplitWarning);
				}
			}

			const ObjDocument& mDocument;
			std::unique_ptr<ImportedScene> mResult;
			std::string mFileName; // không đuôi
			ObjMaterialBuilder mMaterials;
			std::unordered_map<std::uint64_t, glm::dvec3> mSmoothed; // xem SumSmoothNormals
			bool mHasBadNormal = false; // có góc mang "vn" không dùng được
		};
	}

	std::unique_ptr<ImportedScene> ObjSceneImporter::ImportScene(const char* file, size_t maxEntities) {
		try {
			const std::filesystem::path path = PathFromUtf8(file);
			const std::vector<std::byte> bytes = ReadFileBytes(path);
			const ObjDocument document = ObjReader::Read(bytes);
			auto result = SceneBuilder(document, path, mResources).Build(maxEntities);
			for (const std::string& warning : result->Warnings) {
				IP_ENGINE_WARN("ObjSceneImporter::ImportScene: '{}': {}", file, warning);
			}
			IP_ENGINE_DEBUG(
				"ObjSceneImporter::ImportScene: Read {} nodes, {} meshes from '{}'",
				result->Nodes.size(),
				result->CountMeshes(),
				file
			);
			return result;
		}
		// ObjError: file sai. Ngoại lệ khác: không đọc được file, hết bộ nhớ, hoặc hệ thống file từ chối đường dẫn.
		catch (const std::exception& error) {
			IP_ENGINE_ERROR("ObjSceneImporter::ImportScene: Failed to load model '{}': {}", file, error.what());
			return nullptr;
		}
	}
}
