#include <Logger/Logger.hpp>
#include <Model/Formats/ImageFile.hpp>
#include <Model/Formats/MeshFlattener.hpp>
#include <Model/Formats/MetallicRoughnessPacker.hpp>
#include <Model/Formats/Obj/ObjError.hpp>
#include <Model/Formats/Obj/ObjSceneExporter.hpp>
#include <Model/Formats/Obj/ObjText.hpp>
#include <Model/Formats/Obj/ObjWriter.hpp>
#include <Model/Formats/PendingFiles.hpp>
#include <Model/Utf8Path.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <limits>
#include <map>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

namespace Model {
	namespace {
		// Tên mà ObjReader và MtlReader đọc lại đúng như đã ghi: họ cắt khoảng trắng hai đầu, cắt dòng ở "#" đứng sau khoảng
		// trắng, và nối dòng kết thúc bằng "\" với dòng sau.
		std::string ReadableName(std::string_view name) {
			std::string result = NameToUtf8(name);
			for (char& character : result) {
				const auto byte = static_cast<unsigned char>(character);
				if (byte < 0x20 || byte == 0x7F) character = '_';
			}
			result = TrimObjText(result);
			for (size_t i = 0; i < result.size(); ++i) {
				if (result[i] == '#' && (i == 0 || result[i - 1] == ' ')) result[i] = '_';
			}
			if (result.ends_with('\\')) result.back() = '_';
			return result;
		}

		// Tên file hay thư mục đứng trong dòng map_ còn không được bắt đầu bằng "-", vì sẽ bị đọc là tùy chọn.
		std::string ReadableFileName(std::string_view name) {
			std::string result = ReadableName(name);
			if (result.starts_with('-')) result.front() = '_';
			return result;
		}

		// Tên không trùng: tên đã dùng được thêm ".001", ".002".
		class UniqueNames {
		public:
			std::string Add(const std::string& base) {
				if (mUsed.insert(base).second) return base;
				int& last = mLast[base]; // không thử lại từ 1 cho mỗi tên trùng
				while (true) {
					std::string name = std::format("{}.{:03}", base, ++last);
					if (mUsed.insert(name).second) return name;
				}
			}

		private:
			std::unordered_set<std::string> mUsed;
			std::unordered_map<std::string, int> mLast;
		};

		// Tên file MTL và thư mục ảnh ghi cạnh file OBJ.
		struct Companions {
			std::string Library, TextureFolder;
		};

		Companions CompanionsOf(const std::filesystem::path& file) {
			const std::string stem = ReadableFileName(PathToUtf8(file.stem()));
			return { stem + ".mtl", stem + "_textures" };
		}

		bool IsClamp(CoreEngine::WrapMethod method) {
			return method == CoreEngine::WrapMethod::ClampToEdge || method == CoreEngine::WrapMethod::ClampToBorder;
		}

		// MTL chỉ nói được: lặp, hoặc kẹp mép cả hai chiều, với bộ lọc mặc định.
		bool IsSamplerKept(const CoreEngine::TextureConfiguration& sampler) {
			CoreEngine::TextureConfiguration kept;
			if (sampler.WrapSMethod == CoreEngine::WrapMethod::ClampToEdge
				&& sampler.WrapTMethod == CoreEngine::WrapMethod::ClampToEdge) {
				kept.WrapSMethod = kept.WrapTMethod = CoreEngine::WrapMethod::ClampToEdge;
			}
			return sampler == kept;
		}

		using TextureSources = std::unordered_map<const CoreEngine::ITexture*, const ImportedTexture*>;

		TextureSources IndexTextures(const ImportedScene& scene) {
			TextureSources sources;
			for (const ImportedTexture& texture : scene.Textures) sources.try_emplace(texture.Texture, &texture);
			return sources;
		}

		// Vật liệu của file MTL và ảnh của chúng.
		class MaterialBuilder {
		public:
			MaterialBuilder(const ImportedScene& scene, const std::filesystem::path& textureFolder)
				: mFolderName(PathToUtf8(textureFolder.filename()))
				, mFolder(textureFolder, scene.Textures)
				, mSources(IndexTextures(scene)) {}

			// Tên trong file MTL của vật liệu của mesh, thêm vật liệu khi chưa có cái nào giống.
			std::string Add(const ImportedMesh& mesh) {
				ObjMaterial material = Convert(mesh.Material);
				// Chữ ghi ra khi chưa có tên: hai vật liệu giống nhau khi chữ này giống nhau.
				const auto [known, isNew] =
					mByContent.try_emplace(ObjWriter::WriteMtl({ &material, 1 }), mMaterials.size());
				if (isNew) {
					std::string name = ReadableName(mesh.Name);
					if (name.empty()) name = std::format("material_{}", mMaterials.size() + 1);
					material.Name = mNames.Add(name);
					mMaterials.push_back(std::move(material));
				}
				return mMaterials[known->second].Name;
			}

			const std::vector<ObjMaterial>& GetMaterials() const { return mMaterials; }
			const std::vector<ImageFile>& GetImages() const { return mFolder.Images(); }

		private:
			static float Finite(float value) {
				if (!std::isfinite(value)) throw ObjError("a material has a value that is not a finite number");
				return value;
			}

			static glm::vec3 Finite(const glm::vec3& value) {
				for (int i = 0; i < 3; ++i) Finite(value[i]);
				return value;
			}

			ObjMaterial Convert(const ImportedMaterial& source) {
				ObjMaterial result;
				result.Diffuse = Finite(glm::vec3(source.BaseColor));
				// Alpha chỉ có tác dụng khi Blend.
				const float alpha = Finite(source.BaseColor.a);
				result.Dissolve = source.Alpha == AlphaMode::Blend ? std::clamp(alpha, 0.0f, 1.0f) : 1.0f;
				result.DiffuseMap = MapOf(source.BaseColorTexture);
				result.NormalMap = MapOf(source.NormalTexture);
				if (result.NormalMap) {
					result.NormalMap->BumpScale = Finite(source.NormalScale);
					// Ảnh xám ghi "map_Bump" thì khi đọc bị coi là bản đồ độ cao.
					result.NormalMap->IsNorm = IsGray(source.NormalTexture);
				}
				if (const auto* phong = std::get_if<ImportedPhong>(&source.Shading)) ConvertPhong(*phong, result);
				else ConvertPbr(std::get<ImportedPbr>(source.Shading), result);
				return result;
			}

			void ConvertPhong(const ImportedPhong& source, ObjMaterial& result) {
				result.Specular = Finite(source.Specular);
				result.Shininess = Finite(source.Shininess);
				result.Emissive = Finite(source.Emissive);
				// Màu đen mà có map: khi đọc, MTL coi là file chỉ ghi map và thay màu, nên map không được ghi.
				if (*result.Specular != glm::vec3(0.0f)) result.SpecularMap = MapOf(source.SpecularTexture);
				if (*result.Emissive != glm::vec3(0.0f)) result.EmissiveMap = MapOf(source.EmissiveTexture);
			}

			void ConvertPbr(const ImportedPbr& source, ObjMaterial& result) {
				result.Metallic = Finite(source.Metallic);
				result.Roughness = Finite(source.Roughness);
				result.Emissive = Finite(source.Emissive * source.EmissiveStrength);
				if (*result.Emissive != glm::vec3(0.0f)) result.EmissiveMap = MapOf(source.EmissiveTexture);
				if (!source.MetallicRoughnessTexture) return;
				// Khi đọc, map thay cho hệ số: hai ảnh xám đã nhân sẵn hệ số.
				std::tie(result.MetallicMap, result.RoughnessMap) =
					SplitMaps(source.MetallicRoughnessTexture, *result.Metallic, *result.Roughness);
				result.Metallic = result.Roughness = 1.0f;
			}

			const ImportedTexture& SourceOf(const CoreEngine::ITexture* texture) const {
				const auto found = mSources.find(texture);
				if (found == mSources.end()) throw ObjError("a material has a texture whose image is unknown");
				return *found->second;
			}

			const ImageFile& Load(const CoreEngine::ITexture* texture) {
				const ImportedTexture& source = SourceOf(texture);
				// Một ảnh có thể là nhiều texture (khác cách lấy mẫu): chỉ đọc một lần.
				const auto [entry, isNew] = mLoaded.try_emplace({ source.Source, source.EmbeddedBytes.get() });
				if (isNew) entry->second = ImageFile::Load(source);
				return entry->second;
			}

			bool IsGray(const CoreEngine::ITexture* texture) {
				const auto [entry, isNew] = mIsGray.try_emplace(texture);
				if (isNew) entry->second = ImageFile::IsGray(*Load(texture).Bytes).value_or(false);
				return entry->second;
			}

			// Thêm ảnh vào thư mục. Trả về map trỏ tới nó.
			ObjTexture Write(ImageFile image, const std::string& source, const CoreEngine::ITexture* texture) {
				image.Name = ReadableFileName(image.Name);
				const int index = mFolder.Add(std::move(image), source);
				ObjTexture map;
				map.File = mFolderName + "/" + mFolder.Images()[static_cast<size_t>(index)].Name;
				const CoreEngine::TextureConfiguration& sampler = SourceOf(texture).Sampler;
				map.Clamp = IsClamp(sampler.WrapSMethod) && IsClamp(sampler.WrapTMethod);
				return map;
			}

			std::optional<ObjTexture> MapOf(const CoreEngine::ITexture* texture) {
				if (!texture) return std::nullopt;
				const auto [entry, isNew] = mMaps.try_emplace(texture);
				if (isNew) entry->second = Write(Load(texture), SourceOf(texture).Source, texture);
				return entry->second;
			}

			std::pair<ObjTexture, ObjTexture> SplitMaps(
				const CoreEngine::ITexture* texture, float metallic, float roughness
			) {
				const auto [entry, isNew] = mSplit.try_emplace({ texture, metallic, roughness });
				if (!isNew) return entry->second;

				const ImageFile& packed = Load(texture);
				const auto maps = MetallicRoughnessPacker::Split(*packed.Bytes, metallic, roughness);
				if (!maps) throw FileError("the image '" + SourceOf(texture).Source + "' can't be split");
				const std::string stem = packed.Name.substr(0, packed.Name.rfind('.'));
				// Ảnh mới, không phải ảnh nguồn nào: không được ghi đè ảnh cảnh đang đọc.
				const auto write =
					[&](const char* suffix, const std::shared_ptr<const std::vector<unsigned char>>& bytes) {
						return Write({ stem + suffix + ".png", "image/png", bytes }, {}, texture);
					};
				entry->second.first = write("_metallic", maps->Metallic);
				entry->second.second = write("_roughness", maps->Roughness);
				return entry->second;
			}

			std::string mFolderName;
			ImageFolder mFolder;
			TextureSources mSources;
			std::vector<ObjMaterial> mMaterials;
			UniqueNames mNames;
			std::unordered_map<std::string, size_t> mByContent; // chữ của vật liệu không tên -> chỉ số trong mMaterials
			std::map<std::pair<std::string, const void*>, ImageFile> mLoaded;
			std::unordered_map<const CoreEngine::ITexture*, ObjTexture> mMaps;
			std::unordered_map<const CoreEngine::ITexture*, bool> mIsGray;
			std::map<std::tuple<const CoreEngine::ITexture*, float, float>, std::pair<ObjTexture, ObjTexture>> mSplit;
		};

		// Chỉ số của ObjCorner và ObjFace có hạn.
		void CheckRoom(size_t count, size_t added, size_t limit) {
			if (added > limit - count) throw ObjError("there are too many vertices for an OBJ file");
		}

		void AddVertices(const FlatMesh& flat, ObjDocument& document, bool hasColors) {
			const CoreEngine::MeshData& data = flat.Mesh->Data;
			const bool isLinear = std::holds_alternative<ImportedPbr>(flat.Mesh->Material.Shading);
			const auto check = [&](bool isFinite) {
				if (!isFinite) throw ObjError("a vertex of node '" + flat.Node->Name + "' is not a finite number");
			};
			for (size_t vertex = 0; vertex < data.Positions.size(); ++vertex) {
				const glm::vec3& position = flat.Positions[vertex];
				check(std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z));
				document.Positions.push_back(position);
				if (!hasColors) continue;
				glm::vec3 color(1.0f);
				if (HasColors(*flat.Mesh)) {
					const CoreEngine::ColorRGBA& own = data.Colors[vertex];
					color = { own.Red, own.Green, own.Blue };
					check(std::isfinite(color.r) && std::isfinite(color.g) && std::isfinite(color.b));
					color = glm::clamp(color, 0.0f, 1.0f);
					// Màu trong file đã mã hóa gamma; PBR giữ màu tuyến tính.
					if (isLinear) color = glm::pow(color, glm::vec3(1.0f / 2.2f));
				}
				document.Colors.push_back(color);
			}
			if (HasCoordinates(*flat.Mesh)) {
				for (const glm::vec2& coordinate : data.TextureCoordinates) {
					check(std::isfinite(coordinate.x) && std::isfinite(coordinate.y));
					document.Coordinates.push_back(coordinate);
				}
			}
			if (HasNormals(*flat.Mesh)) {
				for (size_t vertex = 0; vertex < data.Normals.size(); ++vertex) {
					document.Normals.push_back(TransformNormal(flat.LinearOf(vertex), data.Normals[vertex]));
				}
			}
		}

		ObjDocument BuildDocument(const std::vector<FlatMesh>& meshes, MaterialBuilder& materials) {
			constexpr size_t MaxPositions = std::numeric_limits<std::uint32_t>::max();
			constexpr size_t MaxAttributes = std::numeric_limits<std::int32_t>::max(); // vt và vn
			const bool hasColors = std::ranges::any_of(meshes, [](const FlatMesh& flat) {
				return HasColors(*flat.Mesh);
			});

			ObjDocument document;
			UniqueNames objects;
			std::unordered_map<std::string, std::uint32_t> materialIndices;
			const ImportedNode* node = nullptr;
			for (const FlatMesh& flat : meshes) {
				// Mesh của một node đứng liền nhau.
				if (flat.Node != node) {
					node = flat.Node;
					const std::string name = ReadableName(node->Name);
					document.Objects.push_back(objects.Add(name.empty() ? "object" : name));
				}
				const std::string material = materials.Add(*flat.Mesh);
				const auto [index, isNew] =
					materialIndices.try_emplace(material, static_cast<std::uint32_t>(document.Materials.size()));
				if (isNew) document.Materials.push_back(material);

				const size_t count = flat.Mesh->Data.Positions.size();
				CheckRoom(document.Positions.size(), count, MaxPositions);
				CheckRoom(document.Coordinates.size(), count, MaxAttributes);
				CheckRoom(document.Normals.size(), count, MaxAttributes);
				CheckRoom(document.Corners.size(), flat.Triangles.size() * 3, MaxPositions);
				const size_t firstPosition = document.Positions.size();
				const size_t firstCoordinate = document.Coordinates.size();
				const size_t firstNormal = document.Normals.size();
				AddVertices(flat, document, hasColors);

				const bool hasCoordinates = HasCoordinates(*flat.Mesh), hasNormals = HasNormals(*flat.Mesh);
				for (const std::array<unsigned int, 3>& triangle : flat.Triangles) {
					ObjFace face;
					face.First = static_cast<std::uint32_t>(document.Corners.size());
					face.Count = 3;
					face.Object = static_cast<std::uint32_t>(document.Objects.size() - 1);
					face.Material = index->second;
					document.Faces.push_back(face);
					for (const unsigned int vertex : triangle) {
						ObjCorner corner;
						corner.Position = static_cast<std::uint32_t>(firstPosition + vertex);
						if (hasCoordinates) corner.Coordinate = static_cast<std::int32_t>(firstCoordinate + vertex);
						if (hasNormals) corner.Normal = static_cast<std::int32_t>(firstNormal + vertex);
						document.Corners.push_back(corner);
					}
				}
			}
			return document;
		}

		// Có node mang hai mesh ghi ra cùng một vật liệu, nên chúng mở lại thành một mesh. Vật liệu được so đúng như khi ghi
		// (đọc cả ảnh), và chỉ cho node nhiều mesh.
		bool HasMergedMeshes(const ImportedScene& scene, const std::vector<bool>& shown) {
			try {
				MaterialBuilder materials(scene, {});
				for (size_t i = 0; i < scene.Nodes.size(); ++i) {
					const std::vector<ImportedMesh>& meshes = scene.Nodes[i].Meshes;
					if (!shown[i] || meshes.size() < 2) continue;
					std::unordered_set<std::string> used;
					for (const ImportedMesh& mesh : meshes) {
						// Mesh không có tam giác nào không được ghi.
						if (mesh.Data.GetIndexCount() >= 3 && !used.insert(materials.Add(mesh)).second) return true;
					}
				}
				return false;
			}
			// Vật liệu không ghi được (ảnh mất, số không hữu hạn): ExportScene sẽ thất bại và ghi log lý do.
			catch (const std::exception&) {
				return false;
			}
		}

		void Save(const ImportedScene& scene, const std::filesystem::path& file) {
			const std::vector<FlatMesh> meshes = FlattenMeshes(scene);
			const Companions companions = CompanionsOf(file);
			const std::filesystem::path directory = file.parent_path();
			const std::filesystem::path textureFolder = directory / PathFromUtf8(companions.TextureFolder);
			MaterialBuilder materials(scene, textureFolder);
			const ObjDocument document = BuildDocument(meshes, materials);

			PendingFiles files;
			if (!materials.GetImages().empty()) files.CreateFolder(textureFolder);
			for (const ImageFile& image : materials.GetImages()) {
				files.Add(textureFolder / PathFromUtf8(image.Name), std::as_bytes(std::span(*image.Bytes)));
			}
			const std::string mtl = ObjWriter::WriteMtl(materials.GetMaterials());
			files.Add(directory / PathFromUtf8(companions.Library), std::as_bytes(std::span(mtl)));
			const std::string obj = ObjWriter::WriteObj(document, companions.Library);
			files.Add(file, std::as_bytes(std::span(obj))); // sau cùng: nó trỏ tới các file kia
			files.Commit();
		}
	}

	std::vector<std::string> ObjSceneExporter::FindDropped(const ImportedScene& scene) const {
		const std::vector<bool> shown = FindShownNodes(scene);
		const TextureSources sources = IndexTextures(scene);
		bool hasHidden = false, hasTree = false, hasOcclusion = false, hasUnlit = false, hasMask = false,
			 hasOpaqueBlend = false, hasSingleSide = false, hasVertexAlpha = false, hasSampler = false,
			 hasLights = false, hasCameras = false, hasSkins = false, hasNoShadow = false, hasAmbient = false,
			 hasBlackMap = false, hasNoShininess = false, hasTangents = false;
		const auto checkSampler = [&](const CoreEngine::ITexture* texture) {
			const auto found = sources.find(texture);
			hasSampler = hasSampler || (found != sources.end() && !IsSamplerKept(found->second->Sampler));
		};
		for (size_t i = 0; i < scene.Nodes.size(); ++i) {
			const ImportedNode& node = scene.Nodes[i];
			hasTree = hasTree || node.Parent >= 0;
			hasLights = hasLights || !node.Lights.empty();
			hasCameras = hasCameras || node.Camera.has_value();
			if (!shown[i]) {
				hasHidden = hasHidden || !node.Meshes.empty();
				continue;
			}
			for (const ImportedMesh& mesh : node.Meshes) {
				const ImportedMaterial& material = mesh.Material;
				hasSkins = hasSkins || mesh.Skin >= 0;
				hasNoShadow = hasNoShadow || !mesh.CastShadows;
				hasMask = hasMask || material.Alpha == AlphaMode::Mask;
				hasOpaqueBlend = hasOpaqueBlend || (material.Alpha == AlphaMode::Blend && material.BaseColor.a >= 1.0f);
				hasSingleSide = hasSingleSide || material.Sides == FaceSides::Single;
				hasVertexAlpha = hasVertexAlpha
					|| (HasColors(mesh)
						&& std::ranges::any_of(mesh.Data.Colors, [](const CoreEngine::ColorRGBA& color) {
							   return color.Alpha < 1.0f;
						   }));
				checkSampler(material.BaseColorTexture);
				checkSampler(material.NormalTexture);
				// Mesh không có tam giác nào không được ghi.
				hasTangents = hasTangents
					|| (material.NormalTexture && !mesh.Data.Tangents.empty() && mesh.Data.GetIndexCount() >= 3);
				if (const auto* phong = std::get_if<ImportedPhong>(&material.Shading)) {
					hasAmbient = hasAmbient || phong->Ambient != ImportedPhong().Ambient;
					hasBlackMap = hasBlackMap || (phong->SpecularTexture && phong->Specular == glm::vec3(0.0f))
						|| (phong->EmissiveTexture && phong->Emissive == glm::vec3(0.0f));
					hasNoShininess = hasNoShininess || !(phong->Shininess > 0.0f);
					checkSampler(phong->SpecularTexture);
					checkSampler(phong->EmissiveTexture);
				} else {
					const auto& pbr = std::get<ImportedPbr>(material.Shading);
					hasOcclusion = hasOcclusion || pbr.OcclusionTexture;
					hasUnlit = hasUnlit || pbr.IsUnlit;
					hasBlackMap =
						hasBlackMap || (pbr.EmissiveTexture && pbr.Emissive * pbr.EmissiveStrength == glm::vec3(0.0f));
					checkSampler(pbr.MetallicRoughnessTexture);
					checkSampler(pbr.EmissiveTexture);
				}
			}
		}

		std::vector<std::string> dropped;
		const auto add = [&](bool isDropped, const char* message) {
			if (isDropped) dropped.emplace_back(message);
		};
		add(hasHidden, "OBJ does not write hidden meshes and nodes");
		add(hasTree, "OBJ has no node tree: each node is written where it is in the scene, without its parent");
		add(HasMergedMeshes(scene, shown),
			"OBJ writes identical materials once, so meshes of a node that share one are read back as one mesh");
		add(hasOcclusion, "OBJ holds no occlusion maps");
		add(hasUnlit, "OBJ has no unlit materials");
		add(hasMask, "OBJ has no alpha cutoff: cut out materials are written as opaque ones");
		add(hasOpaqueBlend, "OBJ reads a Blend material whose base color alpha is 1 back as an opaque one");
		add(hasSingleSide, "OBJ does not say that a material shows one side only");
		add(hasVertexAlpha, "OBJ holds no vertex alpha");
		add(hasSampler, "OBJ keeps only repeated or clamped textures with the default filters, not this sampler");
		add(hasLights, "OBJ holds no lights");
		add(hasCameras, "OBJ holds no cameras");
		add(!scene.Animations.empty(), "OBJ holds no animations");
		add(hasSkins, "OBJ writes a skinned mesh in the pose of its joints");
		add(hasNoShadow, "OBJ does not say that a mesh casts no shadow");
		add(hasAmbient, "OBJ does not keep the ambient color of a material");
		add(hasBlackMap, "OBJ does not keep a specular or emissive map whose color is black");
		add(hasNoShininess, "OBJ reads a shininess of 0 back as the default one");
		add(hasTangents,
			"OBJ holds no tangents: they are made again when the file is opened, so a normal map may shade slightly "
			"differently");
		return dropped;
	}

	std::vector<std::string> ObjSceneExporter::GetCompanionNames(const char* file) const {
		const Companions companions = CompanionsOf(PathFromUtf8(file));
		return { companions.Library, companions.TextureFolder };
	}

	bool ObjSceneExporter::ExportScene(const ImportedScene& scene, const char* file) {
		try {
			Save(scene, PathFromUtf8(file));
			IP_ENGINE_DEBUG("ObjSceneExporter::ExportScene: Wrote '{}'", file);
			return true;
		}
		// ObjError, FlattenError: cảnh không ghi được. FileError và ngoại lệ khác: hệ thống file, ảnh, hết bộ nhớ.
		catch (const std::exception& error) {
			IP_ENGINE_ERROR("ObjSceneExporter::ExportScene: Failed to write '{}': {}", file, error.what());
			return false;
		}
	}
}
