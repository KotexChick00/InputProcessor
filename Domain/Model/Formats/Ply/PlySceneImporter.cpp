#include <Logger/Logger.hpp>
#include <Model/Formats/AsciiNumber.hpp>
#include <Model/Formats/MeshExportOptions.hpp>
#include <Model/Formats/Ply/PlyError.hpp>
#include <Model/Formats/Ply/PlyReader.hpp>
#include <Model/Formats/Ply/PlySceneImporter.hpp>
#include <Model/Formats/PolygonTriangulator.hpp>
#include <Model/Formats/ReadFileBytes.hpp>
#include <Model/Importers/TexturePathResolver.hpp>
#include <Model/Utf8Path.hpp>
#include <Systems/Renderer/Components/MeshTangentGenerator.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <optional>
#include <unordered_map>
#include <unordered_set>

namespace Model {
	namespace {
		constexpr std::uint32_t NoVertex = std::numeric_limits<std::uint32_t>::max();

		// Một góc của tam giác: đỉnh của file, cùng UV và màu mà mặt của nó cho.
		struct Corner {
			std::uint32_t Vertex = 0;
			std::optional<glm::vec2> Coordinates;
			std::optional<CoreEngine::ColorRGBA> Color;
		};

		using Triangle = std::array<Corner, 3>;

		// Đỉnh của file cùng UV và màu của một góc: góc trùng khóa dùng chung một đỉnh.
		using CornerKey = std::array<std::uint32_t, 7>;

		struct CornerKeyHash {
			size_t operator()(const CornerKey& key) const {
				std::uint64_t hash = 14695981039346656037ULL; // FNV-1a
				for (const std::uint32_t value : key) hash = (hash ^ value) * 1099511628211ULL;
				return static_cast<size_t>(hash);
			}
		};

		// Tên thuộc tính importer đọc.
		constexpr std::array<std::string_view, 3> PositionNames{ "x", "y", "z" };
		constexpr std::array<std::string_view, 3> NormalNames{ "nx", "ny", "nz" };
		constexpr std::array<std::array<std::string_view, 2>, 4> CoordinateNames{
			{ { "s", "t" }, { "u", "v" }, { "tx", "ty" }, { "texture_u", "texture_v" } }
		};
		constexpr std::array<std::array<std::string_view, 4>, 3> ColorNames{ {
			{ "red", "green", "blue", "alpha" },
			{ "diffuse_red", "diffuse_green", "diffuse_blue", "diffuse_alpha" },
			{ "r", "g", "b", "" },
		} };
		constexpr std::array<std::string_view, 2> IndexNames{ "vertex_indices", "vertex_index" };
		constexpr std::string_view FaceCoordinatesName = "texcoord";

		// Chỉ giá trị của các thuộc tính này được giữ: Gaussian splat có hàng chục thuộc tính mỗi điểm mà engine không
		// đọc.
		bool IsImportedProperty(std::string_view element, std::string_view property) {
			if (element != "vertex" && element != "face" && element != "tristrips") return false;
			const auto isIn = [&](const auto& names) {
				return std::ranges::find(names, property) != names.end();
			};
			return isIn(PositionNames) || isIn(NormalNames) || isIn(IndexNames) || property == FaceCoordinatesName
				|| std::ranges::any_of(CoordinateNames, isIn) || std::ranges::any_of(ColorNames, isIn);
		}

		bool IsFinite(const glm::vec3& value) {
			return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
		}

		float FiniteOrZero(double value) {
			const float result = NarrowToFloat(value);
			return std::isfinite(result) ? result : 0.0f;
		}

		// Giá trị lớn nhất của một kiểu nguyên; 1 với số thực.
		double ColorScale(PlyType type) {
			switch (type) {
			case PlyType::Int8:    return 127.0;
			case PlyType::Uint8:   return 255.0;
			case PlyType::Int16:   return 32767.0;
			case PlyType::Uint16:  return 65535.0;
			case PlyType::Int32:   return 2147483647.0;
			case PlyType::Uint32:  return 4294967295.0;
			case PlyType::Float32:
			case PlyType::Float64: return 1.0;
			}
			return 1.0;
		}

		class SceneBuilder {
		public:
			explicit SceneBuilder(const PlyDocument& document)
				: mDocument(document)
				, mResult(std::make_unique<ImportedScene>()) {
				for (const std::string& warning : document.Warnings) mResult->Warn(warning);
				ReadOwnHeader();
			}

			// Mesh rỗng (không có Positions) khi file là đám mây điểm.
			std::unique_ptr<ImportedScene> Build(ImportedMesh& mesh) {
				ReadVertices();
				ReadFaces();
				ReadStrips();
				ReportUnread();
				if (mTriangles.empty()) {
					if (mHasFaces) throw PlyError("it has no usable triangles");
					mResult->Warn("there are no faces: a point cloud can't be drawn");
				} else {
					mesh = BuildMesh();
				}
				mResult->Nodes.emplace_back();
				return std::move(mResult);
			}

		private:
			// Header của PlySceneExporter. File khác: 1 đơn vị là 1 m, trục giữ nguyên.
			void ReadOwnHeader() {
				for (const std::string& comment : mDocument.Comments) {
					if (!comment.starts_with("InputProcessor binary PLY")) continue;
					if (comment.find("unit=mm") != std::string::npos) mOptions.Unit = LengthUnit::Millimeter;
					if (comment.find("up=Z") != std::string::npos) mOptions.Up = UpAxis::Z;
				}
			}

			const PlyElement* FindElement(std::string_view name) {
				const auto found = std::ranges::find(mDocument.Elements, name, &PlyElement::Name);
				if (found == mDocument.Elements.end()) return nullptr;
				mReadElements.insert(&*found);
				return &*found;
			}

			// Cả bộ thuộc tính đơn (không phải list) tên names, hoặc không: bộ thiếu không được đánh dấu là đã đọc, để
			// ReportUnread nêu nó.
			template <size_t N>
			std::optional<std::array<const PlyProperty*, N>> FindScalars(
				const PlyElement& element, const std::array<std::string_view, N>& names
			) {
				std::array<const PlyProperty*, N> found{};
				for (size_t i = 0; i < N; ++i) {
					found[i] = element.Find(names[i]);
					if (!found[i] || found[i]->CountType) return std::nullopt;
				}
				mRead.insert(found.begin(), found.end());
				return found;
			}

			const PlyProperty* FindList(const PlyElement& element, std::string_view name) {
				const PlyProperty* property = element.Find(name);
				if (!property || !property->CountType) return nullptr;
				mRead.insert(property);
				return property;
			}

			// List chỉ số đỉnh mà một mặt hay dải tam giác phải có.
			const PlyProperty& IndexList(const PlyElement& element) {
				const PlyProperty* list = FindList(element, IndexNames[0]);
				if (!list) list = FindList(element, IndexNames[1]);
				if (!list) throw PlyError("element '" + element.Name + "' has no list of vertex indices");
				return *list;
			}

			// Rỗng khi element không có màu.
			std::vector<CoreEngine::ColorRGBA> ReadColors(const PlyElement& element) {
				bool isPartial = false;
				for (const auto& names : ColorNames) {
					std::array<const PlyProperty*, 4> channels{};
					for (size_t i = 0; i < 4; ++i) {
						const PlyProperty* property = element.Find(names[i]);
						channels[i] = property && !property->CountType ? property : nullptr;
					}
					if (!channels[0] || !channels[1] || !channels[2]) {
						isPartial = isPartial || channels[0] || channels[1] || channels[2];
						continue;
					}
					std::vector<CoreEngine::ColorRGBA> colors(element.Count, CoreEngine::ColorRGBA(1.0f, 1.0f, 1.0f));
					for (size_t i = 0; i < 4; ++i) {
						if (!channels[i]) continue;
						mRead.insert(channels[i]);
						const double scale = ColorScale(channels[i]->Type);
						for (size_t item = 0; item < element.Count; ++item) {
							const double value = channels[i]->Values[item] / scale;
							// NaN thành 0.
							const float channel = value > 0.0 ? static_cast<float>(std::min(value, 1.0)) : 0.0f;
							CoreEngine::ColorRGBA& color = colors[item];
							(i == 0 ? color.Red : i == 1 ? color.Green : i == 2 ? color.Blue : color.Alpha) = channel;
						}
					}
					return colors;
				}
				if (isPartial) {
					mResult->Warn(
						"colors need red, green and blue: those of element '" + element.Name + "' are not read"
					);
				}
				return {};
			}

			void ReadVertices() {
				const PlyElement* vertices = FindElement("vertex");
				if (!vertices || vertices->Count == 0) throw PlyError("there is no vertex");
				const auto position = FindScalars(*vertices, PositionNames);
				if (!position) throw PlyError("the vertices have no x, y and z");
				const auto [x, y, z] = *position;
				mPositions.reserve(vertices->Count);
				for (size_t i = 0; i < vertices->Count; ++i) {
					const glm::vec3 value(
						NarrowToFloat(x->Values[i]), NarrowToFloat(y->Values[i]), NarrowToFloat(z->Values[i])
					);
					mPositions.push_back(ToEngineSpace(value, mOptions));
				}

				if (const auto normal = FindScalars(*vertices, NormalNames)) {
					const auto [nx, ny, nz] = *normal;
					const MeshExportOptions turnOnly{ LengthUnit::Meter, mOptions.Up };
					mNormals.reserve(vertices->Count);
					for (size_t i = 0; i < vertices->Count; ++i) {
						const glm::dvec3 value(nx->Values[i], ny->Values[i], nz->Values[i]);
						const double length = glm::length(value);
						// (0, 0, 0): tính từ các mặt sau.
						const glm::vec3 normal =
							std::isfinite(length) && length > 0.0 ? glm::vec3(value / length) : glm::vec3(0.0f);
						mNormals.push_back(ToEngineSpace(normal, turnOnly));
					}
				}

				for (const auto& names : CoordinateNames) {
					const auto found = FindScalars(*vertices, names);
					if (!found) continue;
					const auto [u, v] = *found;
					mCoordinates.reserve(vertices->Count);
					for (size_t i = 0; i < vertices->Count; ++i) {
						mCoordinates.emplace_back(FiniteOrZero(u->Values[i]), FiniteOrZero(v->Values[i]));
					}
					break;
				}
				mColors = ReadColors(*vertices);
			}

			std::uint32_t VertexIndex(double value) const {
				if (!(value >= 0.0 && value < static_cast<double>(mPositions.size()) && value == std::floor(value))) {
					throw PlyError("a face index is outside the vertices");
				}
				return static_cast<std::uint32_t>(value);
			}

			void AddTriangle(const Triangle& triangle) {
				if (mTriangles.size() >= NoVertex / 3) throw PlyError("there are too many triangles");
				mTriangles.push_back(triangle);
			}

			// false khi một đỉnh của mặt không phải số hữu hạn.
			bool IsUsable(const std::vector<Corner>& corners) {
				const bool isFinite = std::ranges::all_of(corners, [&](const Corner& corner) {
					return IsFinite(mPositions[corner.Vertex]);
				});
				if (!isFinite) mResult->Warn("faces with a vertex that is not a finite number are skipped");
				return isFinite;
			}

			void ReadFaces() {
				const PlyElement* faces = FindElement("face");
				if (!faces || faces->Count == 0) return;
				mHasFaces = true;
				const PlyProperty& indices = IndexList(*faces);
				const PlyProperty* coordinates = FindList(*faces, FaceCoordinatesName);
				std::vector<CoreEngine::ColorRGBA> colors = ReadColors(*faces);
				if (!colors.empty() && !mColors.empty()) {
					mResult->Warn("the vertices already have colors: the face colors are not read");
					colors.clear();
				}

				std::vector<Corner> corners;
				std::vector<glm::vec3> positions;
				for (size_t face = 0; face < faces->Count; ++face) {
					corners.clear();
					for (std::uint32_t i = indices.Offsets[face]; i < indices.Offsets[face + 1]; ++i) {
						Corner corner;
						corner.Vertex = VertexIndex(indices.Values[i]);
						if (!colors.empty()) corner.Color = colors[face];
						corners.push_back(corner);
					}
					if (corners.size() < 3) {
						mResult->Warn("faces with fewer than three vertices are skipped");
						continue;
					}
					if (coordinates) AddCoordinates(*coordinates, face, corners);
					if (!IsUsable(corners)) continue;
					if (corners.size() == 3) {
						AddTriangle({ corners[0], corners[1], corners[2] });
						continue;
					}
					positions.clear();
					for (const Corner& corner : corners) positions.push_back(mPositions[corner.Vertex]);
					bool isTooLarge = false;
					for (const std::array<std::uint32_t, 3>& part : TriangulatePolygon(positions, &isTooLarge)) {
						AddTriangle({ corners[part[0]], corners[part[1]], corners[part[2]] });
					}
					if (isTooLarge) {
						mResult->Warn(
							"concave faces with too many corners are split as a fan: they may come out wrong"
						);
					}
				}
			}

			// UV theo mặt: hai số cho mỗi góc.
			void AddCoordinates(const PlyProperty& list, size_t face, std::vector<Corner>& corners) {
				const size_t first = list.Offsets[face];
				const size_t count = list.Offsets[face + 1] - first;
				if (count != 2 * corners.size()) {
					mResult->Warn("faces with a wrong number of texture coordinates take none of their own");
					return;
				}
				for (size_t i = 0; i < corners.size(); ++i) {
					corners[i].Coordinates = glm::vec2(
						FiniteOrZero(list.Values[first + 2 * i]), FiniteOrZero(list.Values[first + 2 * i + 1])
					);
				}
			}

			// Dải tam giác: -1 bắt đầu dải mới, chiều đảo xen kẽ. Tam giác lặp đỉnh chỉ để nối dải.
			void ReadStrips() {
				const PlyElement* strips = FindElement("tristrips");
				if (!strips || strips->Count == 0) return;
				mHasFaces = true;
				const PlyProperty& indices = IndexList(*strips);
				std::vector<Corner> corners(3);
				for (size_t strip = 0; strip < strips->Count; ++strip) {
					size_t length = 0;
					std::array<std::uint32_t, 2> previous{};
					for (std::uint32_t i = indices.Offsets[strip]; i < indices.Offsets[strip + 1]; ++i) {
						if (indices.Values[i] == -1.0) {
							length = 0;
							continue;
						}
						const std::uint32_t vertex = VertexIndex(indices.Values[i]);
						if (length >= 2 && vertex != previous[0] && vertex != previous[1]
							&& previous[0] != previous[1]) {
							const bool isFlipped = length % 2 != 0;
							corners[0] = { previous[isFlipped ? 1 : 0], {}, {} };
							corners[1] = { previous[isFlipped ? 0 : 1], {}, {} };
							corners[2] = { vertex, {}, {} };
							if (IsUsable(corners)) AddTriangle({ corners[0], corners[1], corners[2] });
						}
						previous = { previous[1], vertex };
						++length;
					}
				}
			}

			void ReportUnread() {
				for (const PlyElement& element : mDocument.Elements) {
					if (element.Count == 0) continue;
					if (!mReadElements.contains(&element)) {
						mResult->Warn("element '" + element.Name + "' is not read");
						continue;
					}
					std::string names;
					for (const PlyProperty& property : element.Properties) {
						if (mRead.contains(&property)) continue;
						names += (names.empty() ? "" : ", ") + property.Name;
					}
					if (!names.empty()) {
						mResult->Warn("element '" + element.Name + "': these properties are not read: " + names);
					}
				}
			}

			// Đỉnh có normal (0, 0, 0): trung bình các mặt quanh nó, theo diện tích.
			void RepairNormals() {
				std::vector<glm::dvec3> sums(mNormals.size(), glm::dvec3(0.0));
				for (const Triangle& triangle : mTriangles) {
					const glm::dvec3 face = FaceCross(triangle);
					for (const Corner& corner : triangle) sums[corner.Vertex] += face;
				}
				for (size_t i = 0; i < mNormals.size(); ++i) {
					if (mNormals[i] == glm::vec3(0.0f)) mNormals[i] = Normalized(sums[i]);
				}
			}

			glm::dvec3 FaceCross(const Triangle& triangle) const {
				const glm::dvec3 origin(mPositions[triangle[0].Vertex]);
				return glm::cross(
					glm::dvec3(mPositions[triangle[1].Vertex]) - origin,
					glm::dvec3(mPositions[triangle[2].Vertex]) - origin
				);
			}

			static glm::vec3 Normalized(const glm::dvec3& value) {
				const double length = glm::length(value);
				return std::isfinite(length) && length > 0.0 ? glm::vec3(value / length) : glm::vec3(0.0f, 0.0f, 1.0f);
			}

			ImportedMesh BuildMesh() {
				const bool hasNormals = !mNormals.empty();
				if (hasNormals) RepairNormals();
				bool hasFaceCoordinates = false, hasFaceColors = false;
				std::vector<bool> isUsed(mPositions.size());
				for (const Triangle& triangle : mTriangles) {
					for (const Corner& corner : triangle) {
						isUsed[corner.Vertex] = true;
						hasFaceCoordinates = hasFaceCoordinates || corner.Coordinates.has_value();
						hasFaceColors = hasFaceColors || corner.Color.has_value();
					}
				}
				if (std::ranges::find(isUsed, false) != isUsed.end()) {
					mResult->Warn("vertices that no face uses are not read");
				}

				ImportedMesh mesh;
				const bool hasCoordinates = hasFaceCoordinates || !mCoordinates.empty();
				mesh.HasVertexColors = hasFaceColors || !mColors.empty();
				CoreEngine::MeshData& data = mesh.Data;
				const auto write = [&](size_t at, const Corner& corner, const glm::vec3& normal) {
					data.Positions[at] = mPositions[corner.Vertex];
					data.Normals[at] = normal;
					if (corner.Coordinates && !mCoordinates.empty()
						&& *corner.Coordinates != mCoordinates[corner.Vertex]) {
						mResult->Warn(
							"the faces have their own texture coordinates: the differing texture coordinates of the vertices are not read"
						);
					}
					if (hasCoordinates) {
						data.TextureCoordinates[at] = corner.Coordinates.value_or(
							mCoordinates.empty() ? glm::vec2(0.0f) : mCoordinates[corner.Vertex]
						);
					}
					if (mesh.HasVertexColors) {
						data.Colors[at] = corner.Color.value_or(
							mColors.empty() ? CoreEngine::ColorRGBA(1.0f, 1.0f, 1.0f) : mColors[corner.Vertex]
						);
					}
				};
				const auto resize = [&](size_t size) {
					data.Positions.resize(size);
					data.Normals.resize(size);
					if (hasCoordinates) data.TextureCoordinates.resize(size);
					if (mesh.HasVertexColors) data.Colors.resize(size, CoreEngine::ColorRGBA(1.0f, 1.0f, 1.0f));
				};
				data.Indices.reserve(3 * mTriangles.size());

				if (!hasNormals) { // normal phẳng: mỗi tam giác đỉnh riêng
					resize(3 * mTriangles.size());
					for (const Triangle& triangle : mTriangles) {
						const glm::vec3 normal = Normalized(FaceCross(triangle));
						for (const Corner& corner : triangle) {
							const auto at = static_cast<unsigned int>(data.Indices.size());
							write(at, corner, normal);
							data.Indices.push_back(at);
						}
					}
				} else {
					// Đỉnh được dùng giữ thứ tự của file; đỉnh mang UV hay màu khác ở mặt khác được thêm vào sau.
					std::vector<std::uint32_t> slots(mPositions.size(), NoVertex);
					std::uint32_t count = 0;
					for (size_t i = 0; i < mPositions.size(); ++i) {
						if (isUsed[i]) slots[i] = count++;
					}
					resize(count);
					std::vector<bool> isWritten(count);
					std::unordered_map<CornerKey, std::uint32_t, CornerKeyHash> split;
					for (const Triangle& triangle : mTriangles) {
						for (const Corner& corner : triangle) {
							std::uint32_t at = slots[corner.Vertex];
							if (hasFaceCoordinates || hasFaceColors) {
								const glm::vec2 uv = corner.Coordinates.value_or(glm::vec2(-0.0f));
								const CoreEngine::ColorRGBA color =
									corner.Color.value_or(CoreEngine::ColorRGBA(1.0f, 1.0f, 1.0f));
								const CornerKey key{ corner.Vertex,
									std::bit_cast<std::uint32_t>(uv.x),
									std::bit_cast<std::uint32_t>(uv.y),
									std::bit_cast<std::uint32_t>(color.Red),
									std::bit_cast<std::uint32_t>(color.Green),
									std::bit_cast<std::uint32_t>(color.Blue),
									std::bit_cast<std::uint32_t>(color.Alpha) };
								const auto found = split.find(key);
								if (found != split.end()) {
									at = found->second;
								} else {
									if (isWritten[at]) {
										at = static_cast<std::uint32_t>(data.Positions.size());
										resize(at + 1);
									} else {
										isWritten[at] = true;
									}
									split.emplace(key, at);
									write(at, corner, mNormals[corner.Vertex]);
								}
							} else {
								write(at, corner, mNormals[corner.Vertex]);
							}
							data.Indices.push_back(at);
						}
					}
				}
				if (hasCoordinates) CoreEngine::MeshTangentGenerator::Generate(data);
				return mesh;
			}

			const PlyDocument& mDocument;
			std::unique_ptr<ImportedScene> mResult;
			MeshExportOptions mOptions{ LengthUnit::Meter, UpAxis::Y };
			std::vector<glm::vec3> mPositions;
			std::vector<glm::vec3> mNormals; // rỗng khi file không có
			std::vector<glm::vec2> mCoordinates;
			std::vector<CoreEngine::ColorRGBA> mColors;
			std::vector<Triangle> mTriangles;
			bool mHasFaces = false;
			std::unordered_set<const PlyElement*> mReadElements;
			std::unordered_set<const PlyProperty*> mRead;
		};

		// "comment TextureFile <tên>" (MeshLab và nhiều chương trình quét 3D) là texture màu nền.
		void ApplyTexture(
			const PlyDocument& document,
			const std::filesystem::path& folder,
			CoreEngine::BaseResourceManager* resources,
			ImportedMesh& mesh,
			ImportedScene& scene
		) {
			constexpr std::string_view Keyword = "TextureFile ";
			std::vector<std::string_view> names;
			for (const std::string& comment : document.Comments) {
				std::string_view name(comment);
				if (!name.starts_with(Keyword)) continue;
				name.remove_prefix(Keyword.size());
				while (name.starts_with(' ') || name.starts_with('\t')) name.remove_prefix(1);
				if (!name.empty()) names.push_back(name);
			}
			if (names.empty()) return;
			if (names.size() > 1) scene.Warn("the file names several textures: only the first is read");
			if (mesh.Data.TextureCoordinates.empty()) {
				scene.Warn("the file names a texture but has no texture coordinates: the texture is not read");
				return;
			}
			if (!resources) return;
			const std::string path = TexturePathResolver::Resolve(folder, std::string(names.front()));
			const CoreEngine::TextureConfiguration sampler;
			CoreEngine::ITexture* texture =
				resources->CreateTexture(path, CoreEngine::TextureColorSpace::Linear, sampler);
			if (!texture) {
				scene.Warn("the image '" + path + "' can't be read");
				return;
			}
			mesh.Material.BaseColorTexture = texture;
			scene.Textures.push_back({ texture, path, nullptr, sampler });
		}
	}

	std::unique_ptr<ImportedScene> PlySceneImporter::ImportScene(const char* file, size_t /*maxEntities*/) {
		try {
			const std::filesystem::path path = PathFromUtf8(file);
			const std::vector<std::byte> bytes = ReadFileBytes(path);
			const PlyDocument document = PlyReader::Read(bytes, IsImportedProperty);
			ImportedMesh mesh;
			auto result = SceneBuilder(document).Build(mesh);
			if (!mesh.Data.IsEmpty()) {
				ApplyTexture(document, path.parent_path(), mResources, mesh, *result);
				result->Nodes.front().Meshes.push_back(std::move(mesh));
			}
			for (const std::string& warning : result->Warnings) {
				IP_ENGINE_WARN("PlySceneImporter::ImportScene: '{}': {}", file, warning);
			}
			IP_ENGINE_DEBUG("PlySceneImporter::ImportScene: Read {} meshes from '{}'", result->CountMeshes(), file);
			return result;
		}
		// PlyError: file sai. Ngoại lệ khác: không đọc được file, hết bộ nhớ, hoặc hệ thống file từ chối đường dẫn.
		catch (const std::exception& error) {
			IP_ENGINE_ERROR("PlySceneImporter::ImportScene: Failed to load model '{}': {}", file, error.what());
			return nullptr;
		}
	}
}
