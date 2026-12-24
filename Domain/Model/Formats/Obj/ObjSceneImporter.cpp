#include <Logger/Logger.hpp>
#include <Model/Formats/ImageFile.hpp>
#include <Model/Formats/MetallicRoughnessPacker.hpp>
#include <Model/Formats/Obj/MtlReader.hpp>
#include <Model/Formats/Obj/ObjError.hpp>
#include <Model/Formats/Obj/ObjReader.hpp>
#include <Model/Formats/Obj/ObjSceneImporter.hpp>
#include <Model/Formats/Obj/ObjText.hpp>
#include <Model/Formats/PolygonTriangulator.hpp>
#include <Model/Formats/ReadFileBytes.hpp>
#include <Model/Importers/TexturePathResolver.hpp>
#include <Model/Utf8Path.hpp>
#include <Systems/Renderer/Components/MeshTangentGenerator.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <iterator>
#include <map>
#include <optional>
#include <system_error>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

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

		bool IsFile(const std::filesystem::path& path) {
			std::error_code error;
			return std::filesystem::is_regular_file(path, error);
		}

		// Có file mang đúng tên này trong directory. Windows bỏ "x/.." mà không xét x, nên "./a.mtl sub/../b.mtl" thành
		// "b.mtl": thư mục đứng trước mỗi ".." phải có thật.
		bool IsLiteralFile(const std::filesystem::path& directory, const std::filesystem::path& name) {
			if (!IsFile(directory / name)) return false;
			std::filesystem::path before = directory;
			std::error_code error;
			for (const std::filesystem::path& part : name) {
				if (part == ".." && !std::filesystem::is_directory(before, error)) return false;
				before /= part;
			}
			return true;
		}

		// Đuôi ".mtl", không phân biệt hoa thường.
		bool IsLibraryName(std::string_view word) {
			constexpr std::string_view Extension = ".mtl";
			return word.size() >= Extension.size()
				&& std::ranges::equal(
					word.substr(word.size() - Extension.size()), Extension, [](char left, char right) {
						return (left >= 'A' && left <= 'Z' ? left - 'A' + 'a' : left) == right;
					}
				);
		}

		// Đổi các dòng mtllib và usemtl thành ImportedMaterial. Mỗi thư viện, vật liệu và ảnh chỉ đọc một lần; file hỏng có
		// thể nêu rất nhiều tên, nên mọi thứ được tìm bằng bảng tra.
		class MaterialBuilder {
		public:
			// directory, stem: thư mục và tên (không đuôi, UTF-8) của file OBJ. Textures được ghi vào result.
			MaterialBuilder(
				const ObjDocument& document,
				std::filesystem::path directory,
				const std::string& stem,
				CoreEngine::BaseResourceManager* resources,
				ImportedScene& result
			)
				: mDocument(document)
				, mDirectory(std::move(directory))
				, mResources(resources)
				, mResult(result)
				, mMaterials(document.Materials.size()) {
				ReadLibraries(stem);
				for (size_t i = 0; i < mLibrary.size(); ++i) mByName.emplace(mLibrary[i].Name, i);
			}

			// index: chỉ số trong ObjDocument::Materials.
			const ImportedMaterial& Get(std::uint32_t index) {
				std::optional<ImportedMaterial>& material = mMaterials[index];
				if (!material) material = Build(mDocument.Materials[index]);
				return *material;
			}

			// Gọi sau cùng: ImportedScene::Warn tìm lần lượt, nên danh sách dài này chỉ được nối vào khi đã đọc xong.
			void AppendWarnings() {
				mWarned.insert(mResult.Warnings.begin(), mResult.Warnings.end()); // ObjReader có thể đã nêu cùng câu
				for (std::string& warning : mLibraryWarnings) Warn(std::move(warning));
				std::ranges::move(mWarnings, std::back_inserter(mResult.Warnings));
			}

		private:
			struct Map {
				std::string Path; // UTF-8
				CoreEngine::TextureConfiguration Sampler;
				float BumpScale = 1.0f;
			};

			void Warn(std::string message) {
				if (mWarned.insert(message).second) mWarnings.push_back(std::move(message));
			}

			void WarnUnreadable(const std::string& material, const std::string& path) {
				Warn(std::format("material '{}': the image '{}' can't be read", material, path));
			}

			void ReadLibraries(const std::string& stem) {
				bool isMissing = false;
				std::unordered_set<std::string> names;
				for (const std::string& line : mDocument.Libraries) {
					for (const std::string& name : LibraryNames(line)) {
						if (!names.insert(name).second || ReadLibrary(name)) continue;
						Warn(std::format("the material library '{}' is not found", NameToUtf8(name)));
						isMissing = true;
					}
				}
				// Như Assimp: file đổi tên thường vẫn có thư viện cùng tên nằm cạnh.
				if (isMissing) ReadLibrary(stem + ".mtl");
			}

			// Phần còn lại của dòng mtllib là một tên file (được có dấu cách), hoặc nhiều tên cách nhau.
			std::vector<std::string> LibraryNames(const std::string& line) const {
				std::vector<std::string> words;
				std::string_view rest = line;
				for (std::string_view word = NextObjWord(rest); !word.empty(); word = NextObjWord(rest)) {
					words.emplace_back(word);
				}
				if (words.size() <= 1 || IsLiteralFile(mDirectory, PathFromUtf8(NameToUtf8(line)))) return { line };
				// Đường dẫn gãy được tìm theo tên file cuối dòng: dòng nhiều tên mà coi là một thì các tên trước mất mà
				// không có cảnh báo. Nên chỉ coi là một khi không quá một từ mang đuôi ".mtl".
				if (std::ranges::count_if(words, IsLibraryName) <= 1
					&& IsFile(PathFromUtf8(TexturePathResolver::Resolve(mDirectory, line)))) {
					return { line };
				}
				return words;
			}

			// false khi không có file, hoặc không đọc được.
			bool ReadLibrary(const std::string& name) {
				const std::filesystem::path file = PathFromUtf8(TexturePathResolver::Resolve(mDirectory, name));
				if (!IsFile(file)) return false;
				std::error_code error;
				// Đường dẫn thật: "a.mtl", "./a.mtl" và "A.MTL" trên Windows là một file.
				const std::filesystem::path real = std::filesystem::canonical(file, error);
				if (!mReadFiles.insert(PathToUtf8(error ? file : real)).second) return true;
				std::vector<std::byte> bytes;
				try {
					bytes = ReadFileBytes(file);
				} catch (const FileError&) {
					return false;
				}
				MtlReader::Read(bytes, mLibrary, mLibraryWarnings);
				mFolders.resize(mLibrary.size(), file.parent_path());
				return true;
			}

			ImportedMaterial Build(const std::string& usedName) {
				if (usedName.empty()) return {}; // mặt không có usemtl
				const auto found = mByName.find(usedName);
				if (found == mByName.end()) {
					Warn(
						std::format(
							"the material '{}' is not in a material library, so it is the default one",
							NameToUtf8(usedName)
						)
					);
					return {};
				}
				const ObjMaterial& source = mLibrary[found->second];
				const std::filesystem::path& folder = mFolders[found->second];
				const std::string name = NameToUtf8(usedName);
				const bool isPbr = source.Metallic || source.MetallicMap || source.RoughnessMap;
				// PBR chiếu sáng màu tuyến tính nên ảnh màu của nó là sRGB; Phong chiếu sáng màu đã mã hóa gamma.
				const auto colorSpace =
					isPbr ? CoreEngine::TextureColorSpace::Srgb : CoreEngine::TextureColorSpace::Linear;

				ImportedMaterial result;
				const float transparency = source.Transparency.value_or(0.0f);
				const float alpha = std::clamp(source.Dissolve.value_or(1.0f - transparency), 0.0f, 1.0f);
				result.BaseColor = glm::vec4(source.Diffuse.value_or(glm::vec3(1.0f)), alpha);
				if (alpha < 1.0f) result.Alpha = AlphaMode::Blend;
				result.BaseColorTexture = Load(Find(source.DiffuseMap, folder), colorSpace, name);
				ReadNormalMap(source, folder, name, result);

				CoreEngine::ITexture* emissiveMap = Load(Find(source.EmissiveMap, folder), colorSpace, name);
				// Màu đen mà có map thì lấy trắng: nhân với đen thì map không còn tác dụng.
				glm::vec3 emissive = source.Emissive.value_or(glm::vec3(0.0f));
				if (emissiveMap && emissive == glm::vec3(0.0f)) emissive = glm::vec3(1.0f);

				if (isPbr) {
					ImportedPbr pbr;
					pbr.Metallic = source.Metallic.value_or(0.0f);
					pbr.Roughness = source.Roughness.value_or(1.0f);
					pbr.Emissive = emissive;
					pbr.EmissiveTexture = emissiveMap;
					ReadMetallicRoughness(source, folder, name, pbr);
					if (source.Specular || source.Shininess) {
						Warn("'Ks' and 'Ns' of a metallic-roughness material are not used");
					}
					if (mResources && source.SpecularMap) {
						Warn(std::format("material '{}' has a specular map, which is not read", name));
					}
					result.Shading = pbr;
				} else {
					ImportedPhong phong;
					phong.Emissive = emissive;
					phong.EmissiveTexture = emissiveMap;
					ReadHighlight(source, folder, name, phong);
					if (source.Roughness) {
						Warn(
							std::format(
								"material '{}' has 'Pr' but no metallic value or map, so it is a Phong material and 'Pr' "
								"is not used",
								name
							)
						);
					}
					result.Shading = phong;
				}
				return result;
			}

			// Cùng luật với AssimpMaterialReader::ReadHighlight: chỉ thay mặc định khi file có cả Ks và Ns.
			void ReadHighlight(
				const ObjMaterial& source,
				const std::filesystem::path& folder,
				const std::string& name,
				ImportedPhong& phong
			) {
				phong.SpecularTexture =
					Load(Find(source.SpecularMap, folder), CoreEngine::TextureColorSpace::Linear, name);
				if (source.Specular.has_value() != source.Shininess.has_value()) {
					Warn("a material with only one of 'Ks' and 'Ns' keeps the default highlight");
				}
				if (!source.Specular || !source.Shininess) return;
				// Màu đen mà có map: file chỉ ghi map_Ks. Nhân với màu đen thì map không còn tác dụng.
				const bool isOnlyMap = phong.SpecularTexture && *source.Specular == glm::vec3(0.0f);
				if (!isOnlyMap) phong.Specular = *source.Specular;
				if (*source.Shininess > 0.0f) phong.Shininess = *source.Shininess; // 0: vệt sáng rộng khắp mặt
			}

			// "norm", "map_Kn" là normal map. "bump" theo đặc tả MTL là độ cao, nhưng Blender ghi normal map vào đó: ảnh có
			// màu là normal map, ảnh xám thì không.
			void ReadNormalMap(
				const ObjMaterial& source,
				const std::filesystem::path& folder,
				const std::string& name,
				ImportedMaterial& result
			) {
				std::optional<Map> normal = Find(source.NormalMap, folder);
				const std::optional<Map> bump = Find(source.BumpMap, folder);
				if (normal) {
					if (bump && bump->Path != normal->Path) {
						Warn(
							std::format("material '{}' has a bump map beside its normal map, which is not used", name)
						);
					}
				} else if (bump) {
					const std::optional<bool> isGray = IsGray(bump->Path);
					if (!isGray) WarnUnreadable(name, bump->Path);
					else if (*isGray) {
						Warn(
							std::format(
								"material '{}' has a bump map of heights (a gray image), which is not used", name
							)
						);
					} else {
						normal = bump;
					}
				}
				result.NormalTexture = Load(normal, CoreEngine::TextureColorSpace::Linear, name);
				if (normal && result.NormalTexture) result.NormalScale = normal->BumpScale;
			}

			// Map thay cho hệ số của file.
			void ReadMetallicRoughness(
				const ObjMaterial& source,
				const std::filesystem::path& folder,
				const std::string& name,
				ImportedPbr& pbr
			) {
				std::optional<Map> metallic = Find(source.MetallicMap, folder);
				std::optional<Map> roughness = Find(source.RoughnessMap, folder);
				if (metallic && roughness && metallic->Path == roughness->Path) {
					// Cùng một ảnh: coi là đã ghép sẵn (roughness ở G, metallic ở B).
					pbr.MetallicRoughnessTexture = Load(metallic, CoreEngine::TextureColorSpace::Linear, name);
					if (pbr.MetallicRoughnessTexture) pbr.Metallic = pbr.Roughness = 1.0f;
					return;
				}
				// Bỏ ảnh không giải mã được, ghép phần còn lại.
				for (std::optional<Map>* map : { &metallic, &roughness }) {
					if (*map && !IsReadable((*map)->Path)) {
						WarnUnreadable(name, (*map)->Path);
						map->reset();
					}
				}
				if (!metallic && !roughness) return;
				pbr.MetallicRoughnessTexture = Pack(metallic, roughness, name);
				if (!pbr.MetallicRoughnessTexture) return;
				if (metallic) pbr.Metallic = 1.0f;
				if (roughness) pbr.Roughness = 1.0f;
			}

			// metallic, roughness: ảnh đọc được, có ít nhất một. nullptr khi không ghép được.
			CoreEngine::ITexture* Pack(
				const std::optional<Map>& metallic, const std::optional<Map>& roughness, const std::string& name
			) {
				const CoreEngine::TextureConfiguration sampler =
					metallic ? metallic->Sampler : roughness.value_or(Map()).Sampler;
				const auto [entry, isNew] = mPacked.try_emplace(
					{ metallic ? metallic->Path : std::string(), roughness ? roughness->Path : std::string(), sampler },
					nullptr
				);
				if (!isNew) return entry->second;

				const auto packed = MetallicRoughnessPacker::Pack(
					metallic ? &Bytes(metallic->Path) : nullptr, roughness ? &Bytes(roughness->Path) : nullptr
				);
				if (!packed) { // quá lớn, hoặc không ghi được
					Warn(
						std::format(
							"material '{}': its metallic and roughness maps can't be combined into one image of at most "
							"{} pixels on a side, so they are not used",
							name,
							MetallicRoughnessPacker::MaxSize
						)
					);
					return nullptr;
				}
				const std::string label = std::format("metallic roughness image {}", mPacked.size() - 1);
				entry->second = mResources->CreateTextureFromMemory(
					packed->data(),
					static_cast<unsigned int>(packed->size()),
					CoreEngine::TextureColorSpace::Linear,
					sampler
				);
				if (entry->second) Record(entry->second, label, packed, sampler);
				else WarnUnreadable(name, label);
				return entry->second;
			} // NOLINT(clang-analyzer-cplusplus.NewDeleteLeaks): mResult.Textures còn giữ packed (shared_ptr)

			// Rỗng khi file không nêu map, hoặc không có resource manager. folder: thư mục của file MTL.
			std::optional<Map> Find(
				const std::optional<ObjTexture>& texture, const std::filesystem::path& folder
			) const {
				if (!texture || !mResources) return std::nullopt;
				Map map;
				// Gọn "./" và "..", để một ảnh chỉ có một đường dẫn.
				map.Path =
					PathToUtf8(PathFromUtf8(TexturePathResolver::Resolve(folder, texture->File)).lexically_normal());
				if (texture->Clamp) {
					map.Sampler.WrapSMethod = map.Sampler.WrapTMethod = CoreEngine::WrapMethod::ClampToEdge;
				}
				map.BumpScale = texture->BumpScale;
				return map;
			}

			CoreEngine::ITexture* Load(
				const std::optional<Map>& map, CoreEngine::TextureColorSpace colorSpace, const std::string& material
			) {
				if (!map) return nullptr;
				const auto [entry, isNew] = mLoaded.try_emplace({ map->Path, colorSpace, map->Sampler }, nullptr);
				if (isNew) {
					entry->second = mResources->CreateTexture(map->Path, colorSpace, map->Sampler);
					if (entry->second) Record(entry->second, map->Path, nullptr, map->Sampler);
				}
				if (!entry->second) WarnUnreadable(material, map->Path);
				return entry->second;
			}

			void Record(
				CoreEngine::ITexture* texture,
				const std::string& source,
				std::shared_ptr<const std::vector<unsigned char>> bytes,
				const CoreEngine::TextureConfiguration& sampler
			) {
				if (mRecorded.insert(texture).second) {
					mResult.Textures.push_back({ texture, source, std::move(bytes), sampler });
				}
			}

			// Nội dung file ảnh; rỗng khi không đọc được.
			const std::vector<unsigned char>& Bytes(const std::string& path) {
				const auto [entry, isNew] = mBytes.try_emplace(path);
				if (isNew) {
					try {
						const std::vector<std::byte> bytes = ReadFileBytes(PathFromUtf8(path));
						const auto* begin = reinterpret_cast<const unsigned char*>(bytes.data());
						entry->second.assign(begin, begin + bytes.size());
					} catch (const FileError&) {
						entry->second.clear(); // như ảnh hỏng: người gọi cảnh báo
					}
				}
				return entry->second;
			}

			std::optional<bool> IsGray(const std::string& path) {
				const auto [entry, isNew] = mIsGray.try_emplace(path);
				if (isNew) entry->second = ImageFile::IsGray(Bytes(path));
				return entry->second;
			}

			bool IsReadable(const std::string& path) {
				const auto [entry, isNew] = mIsReadable.try_emplace(path);
				if (isNew) entry->second = MetallicRoughnessPacker::CanRead(Bytes(path));
				return entry->second;
			}

			const ObjDocument& mDocument;
			std::filesystem::path mDirectory;
			CoreEngine::BaseResourceManager* mResources;
			ImportedScene& mResult;

			std::vector<ObjMaterial> mLibrary;
			std::vector<std::filesystem::path> mFolders; // thư mục của file MTL của từng vật liệu trong mLibrary
			std::unordered_map<std::string_view, size_t> mByName; // tên -> chỉ số trong mLibrary
			std::unordered_set<std::string> mReadFiles;
			std::vector<std::optional<ImportedMaterial>> mMaterials; // theo chỉ số trong ObjDocument::Materials

			std::map<
				std::tuple<std::string, CoreEngine::TextureColorSpace, CoreEngine::TextureConfiguration>,
				CoreEngine::ITexture*>
				mLoaded;
			// Ảnh ghép, theo đường dẫn hai map (rỗng: không có) và cách lấy mẫu.
			std::map<std::tuple<std::string, std::string, CoreEngine::TextureConfiguration>, CoreEngine::ITexture*>
				mPacked;
			std::unordered_set<const CoreEngine::ITexture*> mRecorded;
			std::unordered_map<std::string, std::vector<unsigned char>> mBytes;
			std::unordered_map<std::string, std::optional<bool>> mIsGray;
			std::unordered_map<std::string, bool> mIsReadable;

			// MtlReader giới hạn số câu của danh sách nó nhận, nên nó có danh sách riêng.
			std::vector<std::string> mLibraryWarnings;
			std::vector<std::string> mWarnings;
			std::unordered_set<std::string> mWarned;
		};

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
					if (!mDocument.Faces.empty()) throw ObjError("it has no usable face");
					mResult->Warn("there are no faces: a point cloud can't be drawn");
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
				// Node nhiều mesh cần thêm một node con cho mỗi mesh (xem ModelNodeBuilder).
				size_t entityCount = nodeCount;
				for (const std::vector<MeshFaces>& node : meshes) {
					if (node.size() > 1) entityCount += node.size();
				}
				if (nodeCount > 1 && entityCount > maxEntities) {
					mResult->Warn(
						std::format(
							"it needs {} entities (limit {}), so it is merged into one node", entityCount, maxEntities
						)
					);
					mResult->Flattened = true;
					nodeCount = 1;
					meshes = GroupFaces(faces, nodeCount);
				}

				for (size_t i = 1; i < nodeCount; ++i) {
					ImportedNode& node = mResult->Nodes.emplace_back();
					node.Name = NameToUtf8((*names)[i]);
					node.Parent = 0;
				}
				for (size_t i = 0; i < nodeCount; ++i) {
					for (const MeshFaces& mesh : meshes[i]) mResult->Nodes[i].Meshes.push_back(BuildMesh(mesh));
				}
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
						mResult->Warn("faces with fewer than three vertices are skipped");
						continue;
					}
					const bool isFinite = std::ranges::all_of(CornersOf(face), [&](const ObjCorner& corner) {
						const glm::vec3& position = mDocument.Positions[corner.Position];
						return std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z);
					});
					if (isFinite) faces.push_back(&face);
					else mResult->Warn("faces with a vertex that is not a finite number are skipped");
				}
				return faces;
			}

			void ReportUnusedVertices() {
				std::vector<bool> isUsed(mDocument.Positions.size());
				for (const ObjCorner& corner : mDocument.Corners) isUsed[corner.Position] = true;
				if (std::ranges::find(isUsed, false) != isUsed.end()) {
					mResult->Warn("vertices that no face uses are not read");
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
					mResult->Warn("concave faces with too many corners are split as a fan: they may come out wrong");
				}
			}

			const ObjDocument& mDocument;
			std::unique_ptr<ImportedScene> mResult;
			std::string mFileName; // không đuôi
			MaterialBuilder mMaterials;
			std::unordered_map<std::uint64_t, glm::dvec3> mSmoothed; // xem SumSmoothNormals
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
