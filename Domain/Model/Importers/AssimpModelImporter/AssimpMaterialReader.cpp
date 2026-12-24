#include "AssimpMaterialReader.hpp"
#include <Logger/Logger.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpCommon.hpp>
#include <Model/Importers/AssimpModelImporter/MetallicRoughnessPacker.hpp>
#include <Model/Importers/TexturePathResolver.hpp>
#include <Model/Utf8Path.hpp>
#include <assimp/GltfMaterial.h>
#include <assimp/ObjMaterial.h>
#include <format>
#include <fstream>
#include <iterator>
#include <utility>
#include <vector>

namespace Model {
	namespace {
		// Nhãn của ảnh nhúng trong file model (ImportedTexture::Source): "embedded image 0" cho "*0" của
		// glTF/GLB. Không chứa ký tự cấm trong tên file (\ / : * ? " < > |): ô chọn file của Editor từ chối chúng.
		std::string EmbeddedTextureSource(const std::string& name) {
			std::string label = !name.empty() && name[0] == '*' ? name.substr(1) : name;
			for (char& character : label) {
				if (std::string("\\/:*?\"<>|").find(character) != std::string::npos) character = '_';
			}
			return "embedded image " + label;
		}

		CoreEngine::WrapMethod ToWrapMethod(aiTextureMapMode mode) {
			switch (mode) {
			case aiTextureMapMode_Clamp:  return CoreEngine::WrapMethod::ClampToEdge;
			case aiTextureMapMode_Mirror: return CoreEngine::WrapMethod::MirroedRepeat;
			default:                      return CoreEngine::WrapMethod::Repeat;
			}
		}

		// Nội dung file ảnh: của ảnh nhúng, hoặc đọc từ path. File không mở được thì rỗng.
		std::shared_ptr<const std::vector<unsigned char>> ReadImage(
			const std::string& path, const aiTexture* embedded
		) {
			if (embedded) {
				const auto* bytes = reinterpret_cast<const unsigned char*>(embedded->pcData);
				return std::make_shared<const std::vector<unsigned char>>(bytes, bytes + embedded->mWidth);
			}
			std::ifstream stream(PathFromUtf8(path), std::ios::binary);
			return std::make_shared<const std::vector<unsigned char>>(
				std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()
			);
		}

		bool IsIdentity(const aiUVTransform& transform) {
			return transform.mTranslation == aiVector2D(0.0f, 0.0f) && transform.mScaling == aiVector2D(1.0f, 1.0f)
				&& transform.mRotation == 0.0f;
		}

		// Màu phát sáng của file. Màu đen mà có map thì lấy trắng, như map specular.
		glm::vec3 ReadEmissiveColor(const aiMaterial* material, bool hasMap) {
			aiColor3D color(0.0f, 0.0f, 0.0f);
			material->Get(AI_MATKEY_COLOR_EMISSIVE, color);
			if (hasMap && color == aiColor3D(0.0f, 0.0f, 0.0f)) return glm::vec3(1.0f);
			return glm::vec3(color.r, color.g, color.b);
		}

		float ReadEmissiveIntensity(const aiMaterial* material) {
			float intensity = 1.0f;
			material->Get(AI_MATKEY_EMISSIVE_INTENSITY, intensity); // không có thì giữ 1
			return intensity;
		}

		// Vật liệu của file có khoá "$raw." mang tên này: thuộc tính mà Assimp không tự đọc.
		bool HasRawProperty(const aiMaterial& material, const char* key) {
			aiString value;
			return material.Get(key, aiTextureType_UNKNOWN, 0, value) == AI_SUCCESS;
		}

		// true: vật liệu Stingray của Maya tắt một map ("use_*_map" = 0) dù vẫn có ảnh nối vào.
		bool IsSwitchedOff(const aiMaterial& material, const char* key, unsigned int type, unsigned int index) {
			float use = 1.0f;
			return material.Get(key, type, index, use) == AI_SUCCESS && use == 0.0f;
		}

		// Ô chứa map roughness của mặt. Standard Surface của Maya để nó ở ô riêng, còn "diffuseRoughness" của nó, mà
		// Assimp xếp vào DIFFUSE_ROUGHNESS, là đại lượng khác.
		aiTextureType RoughnessMapType(const aiMaterial& material) {
			return material.GetTextureCount(aiTextureType_MAYA_SPECULAR_ROUGHNESS) > 0
				? aiTextureType_MAYA_SPECULAR_ROUGHNESS
				: aiTextureType_DIFFUSE_ROUGHNESS;
		}

		// "bump_map" của 3ds Max, mà Assimp xếp chung ô với normal map, có thể là bản đồ độ cao. "norm_map" ghi đè nó.
		bool HasMaxBumpMap(const aiMaterial& material) {
			return HasRawProperty(material, "$raw.3dsMax|Parameters|bump_map|file")
				&& !HasRawProperty(material, "$raw.3dsMax|main|norm_map|file");
		}

		// Ô chứa normal map: NORMALS, còn vật liệu PBR của Maya và 3ds Max thì NORMAL_CAMERA.
		aiTextureType NormalMapType(const aiMaterial& material) {
			if (material.GetTextureCount(aiTextureType_NORMALS) > 0 || HasMaxBumpMap(material))
				return aiTextureType_NORMALS;
			return aiTextureType_NORMAL_CAMERA;
		}

		// Map metalness của vật liệu. Trong FBX, Assimp còn xếp vào ô đó map ReflectionFactor của vật liệu Phong cũ: map đó
		// không tính. Không so đường dẫn: ảnh nhúng có hai đường dẫn khác nhau ở hai khoá. Thay vào đó xem file có một trong các
		// thuộc tính metalness thật không.
		bool HasMetalnessMap(const aiMaterial& material, bool isFbx) {
			if (material.GetTextureCount(aiTextureType_METALNESS) == 0) return false;
			if (!isFbx) return true;
			for (const char* key : {
					 "$raw.Maya|metalness|file",
					 "$raw.Maya|TEX_metallic_map|file",
					 "$raw.3dsMax|Parameters|metalness_map|file",
					 "$raw.3dsMax|main|metalness_map|file",
				 }) {
				if (HasRawProperty(material, key)) return true;
			}
			// ReflectionFactor là LayeredTexture thì không có khoá $raw, chỉ có cách trộn của các lớp.
			int operation = 0;
			return !HasRawProperty(material, "$raw.ReflectionFactor|file")
				&& material.Get(_AI_MATKEY_TEXOP_BASE, aiTextureType_METALNESS, 0, operation) != AI_SUCCESS;
		}

		// Đọc màu và số mũ của vệt sáng vào phong (SpecularTexture đã có). File không nêu thì giữ mặc định: khi đó màu
		// mà Assimp đưa ra là nó tự đặt (trắng cho STL và PLY), và nó không cho số mũ.
		void ReadHighlight(const aiMaterial* material, ImportedPhong& phong) {
			if (material->GetName() == aiString(AI_DEFAULT_MATERIAL_NAME))
				return; // Assimp thêm cho mesh không có vật liệu
			aiColor3D color;
			float shininess = 0.0f;
			if (material->Get(AI_MATKEY_COLOR_SPECULAR, color) != AI_SUCCESS
				|| material->Get(AI_MATKEY_SHININESS, shininess) != AI_SUCCESS)
				return;

			// Vật liệu Lambert (COLLADA) không có vệt sáng, nhưng Assimp vẫn cho màu và số mũ mặc định của nó. File OBJ
			// thì không dựa vào kiểu này được: Assimp coi mọi `illum` khác 0 và 2, kể cả khi file không ghi, là Gouraud.
			int shading = aiShadingMode_Phong;
			int objIllumination = 0;
			material->Get(AI_MATKEY_SHADING_MODEL, shading);
			const bool isObj = material->Get(AI_MATKEY_OBJ_ILLUM, objIllumination) == AI_SUCCESS;
			if (!isObj && (shading == aiShadingMode_Gouraud || shading == aiShadingMode_NoShading)) {
				phong.Specular = glm::vec3(0.0f);
				return;
			}

			float strength = 1.0f;
			material->Get(AI_MATKEY_SHININESS_STRENGTH, strength); // FBX và 3DS để hệ số của màu ở đây
			// Màu đen mà có map: file OBJ chỉ ghi map_Ks. Nhân với màu đen thì map không còn tác dụng.
			const bool isOnlyMap = phong.SpecularTexture && color == aiColor3D(0.0f, 0.0f, 0.0f);
			if (!isOnlyMap) phong.Specular = glm::vec3(color.r, color.g, color.b) * strength;
			if (shininess > 0.0f) phong.Shininess = shininess; // 0: file không ghi, hoặc vệt sáng rộng khắp mặt
		}
	}

	bool IsMetallicRoughness(const aiMaterial& material, bool isFbx) {
		float factor = 0.0f;
		return material.Get(AI_MATKEY_METALLIC_FACTOR, factor) == AI_SUCCESS || HasMetalnessMap(material, isFbx)
			|| material.GetTextureCount(RoughnessMapType(material)) > 0;
	}

	AssimpMaterialReader::AssimpMaterialReader(
		CoreEngine::BaseResourceManager* resources, const aiScene& scene, std::string directory, ImportedScene& result
	)
		: mResources(resources)
		, mScene(scene)
		, mDirectory(std::move(directory))
		, mResult(result) {}

	ImportedMaterial AssimpMaterialReader::Read(const aiMesh& mesh) {
		const aiMaterial* material = mScene.mMaterials[mesh.mMaterialIndex];
		ImportedMaterial result;

		aiColor4D color(1.0f, 1.0f, 1.0f, 1.0f);
		if (material->Get(AI_MATKEY_BASE_COLOR, color) != AI_SUCCESS) {
			material->Get(AI_MATKEY_COLOR_DIFFUSE, color);
			// Không lấy alpha của màu diffuse: COLLADA khai báo độ trong suốt riêng, file đục vẫn có thể ghi alpha 0.
			float opacity = 1.0f;
			material->Get(AI_MATKEY_OPACITY, opacity); // không có thì giữ 1
			color.a = opacity;
		}
		result.BaseColor = glm::vec4(color.r, color.g, color.b, color.a);

		aiString alphaMode;
		if (material->Get(AI_MATKEY_GLTF_ALPHAMODE, alphaMode) == AI_SUCCESS) { // chỉ glTF có khoá này
			bool doubleSided = false;
			material->Get(AI_MATKEY_TWOSIDED, doubleSided);
			result.Sides = doubleSided ? FaceSides::Double : FaceSides::Single;
			const std::string mode = alphaMode.C_Str();
			if (mode == "BLEND") {
				result.Alpha = AlphaMode::Blend;
			} else if (mode == "MASK") {
				result.Alpha = AlphaMode::Mask;
				float cutoff = 0.5f;
				if (material->Get(AI_MATKEY_GLTF_ALPHACUTOFF, cutoff) == AI_SUCCESS) result.AlphaCutoff = cutoff;
			}
		} else if (color.a < 0.999f) {
			result.Alpha = AlphaMode::Blend;
		}

		const bool isPbr = IsMetallicRoughness(*material, IsFbx(mScene));
		// PBR chiếu sáng màu tuyến tính nên ảnh màu của nó là sRGB; Phong chiếu sáng màu đã mã hóa gamma.
		const auto colorSpace = isPbr ? CoreEngine::TextureColorSpace::Srgb : CoreEngine::TextureColorSpace::Linear;
		if (!IsSwitchedOff(*material, AI_MATKEY_USE_COLOR_MAP))
			result.BaseColorTexture = LoadTexture(mesh, aiTextureType_BASE_COLOR, colorSpace);
		if (!result.BaseColorTexture) result.BaseColorTexture = LoadTexture(mesh, aiTextureType_DIFFUSE, colorSpace);
		if (isPbr) result.Shading = ReadPbr(mesh);
		else result.Shading = ReadPhong(mesh);
		// Công tắc của normal map không có khoá riêng của Assimp.
		if (!IsSwitchedOff(*material, "$raw.Maya|use_normal_map", aiTextureType_NONE, 0))
			result.NormalTexture = LoadTexture(mesh, NormalMapType(*material), CoreEngine::TextureColorSpace::Linear);
		material->Get(AI_MATKEY_GLTF_TEXTURE_SCALE(aiTextureType_NORMALS, 0), result.NormalScale); // không có thì giữ 1
		if (mResources) ReportSkippedMaps(material, isPbr);
		return result;
	}

	ImportedPhong AssimpMaterialReader::ReadPhong(const aiMesh& mesh) {
		const aiMaterial* material = mScene.mMaterials[mesh.mMaterialIndex];
		ImportedPhong phong;
		phong.SpecularTexture = LoadTexture(mesh, aiTextureType_SPECULAR, CoreEngine::TextureColorSpace::Linear);
		ReadHighlight(material, phong);
		phong.EmissiveTexture = LoadEmissiveTexture(mesh, CoreEngine::TextureColorSpace::Linear);
		// Phong không có hệ số riêng cho cường độ: nhân vào màu.
		phong.Emissive =
			ReadEmissiveColor(material, phong.EmissiveTexture != nullptr) * ReadEmissiveIntensity(material);
		return phong;
	}

	ImportedPbr AssimpMaterialReader::ReadPbr(const aiMesh& mesh) {
		const aiMaterial* material = mScene.mMaterials[mesh.mMaterialIndex];
		ImportedPbr pbr;
		pbr.Metallic = 0.0f; // file không nêu thì không phải kim loại (glTF mặc định 1); Roughness giữ 1
		material->Get(AI_MATKEY_METALLIC_FACTOR, pbr.Metallic);
		material->Get(AI_MATKEY_ROUGHNESS_FACTOR, pbr.Roughness);
		ReadMetallicRoughness(mesh, pbr);
		pbr.EmissiveTexture = LoadEmissiveTexture(mesh, CoreEngine::TextureColorSpace::Srgb);
		pbr.Emissive = ReadEmissiveColor(material, pbr.EmissiveTexture != nullptr);
		pbr.EmissiveStrength = ReadEmissiveIntensity(material);
		if (!IsSwitchedOff(*material, AI_MATKEY_USE_AO_MAP)) {
			pbr.OcclusionTexture =
				LoadTexture(mesh, aiTextureType_AMBIENT_OCCLUSION, CoreEngine::TextureColorSpace::Linear);
		}
		return pbr;
	}

	void AssimpMaterialReader::ReadMetallicRoughness(const aiMesh& mesh, ImportedPbr& pbr) {
		const aiMaterial& material = *mScene.mMaterials[mesh.mMaterialIndex];
		std::optional<Map> metallic;
		if (HasMetalnessMap(material, IsFbx(mScene)) && !IsSwitchedOff(material, AI_MATKEY_USE_METALLIC_MAP)) {
			metallic = FindMap(mesh, aiTextureType_METALNESS);
		}
		std::optional<Map> roughness;
		if (!IsSwitchedOff(material, AI_MATKEY_USE_ROUGHNESS_MAP)) {
			roughness = FindMap(mesh, RoughnessMapType(material));
		}
		if (!metallic && !roughness) return;

		PackedImage image;
		if (metallic && roughness && metallic->Embedded == roughness->Embedded
			&& (metallic->Embedded || metallic->Path == roughness->Path)) {
			// Cùng một ảnh: coi là đã ghép sẵn (roughness ở G, metallic ở B).
			image.Texture = LoadMap(mesh, *metallic, CoreEngine::TextureColorSpace::Linear);
			image.HasMetallic = image.HasRoughness = image.Texture != nullptr;
		} else {
			image = PackMaps(mesh, metallic, roughness);
		}
		pbr.MetallicRoughnessTexture = image.Texture;
		// Map thay cho hệ số của file.
		if (image.HasMetallic) pbr.Metallic = 1.0f;
		if (image.HasRoughness) pbr.Roughness = 1.0f;
	}

	AssimpMaterialReader::PackedImage AssimpMaterialReader::PackMaps(
		const aiMesh& mesh, const std::optional<Map>& metallic, const std::optional<Map>& roughness
	) {
		const CoreEngine::TextureConfiguration sampler =
			metallic ? metallic->Sampler : roughness.value_or(Map()).Sampler;
		auto [entry, isNew] = mPackedImages.try_emplace(
			{ metallic ? metallic->Path : std::string(), roughness ? roughness->Path : std::string(), sampler }
		);
		PackedImage& image = entry->second;
		if (!isNew) return image;

		auto metallicBytes = metallic ? ReadImage(metallic->Path, metallic->Embedded) : nullptr;
		auto roughnessBytes = roughness ? ReadImage(roughness->Path, roughness->Embedded) : nullptr;
		auto packed = MetallicRoughnessPacker::Pack(metallicBytes.get(), roughnessBytes.get());
		if (!packed) { // bỏ ảnh không giải mã được, ghép phần còn lại
			if (metallic && !MetallicRoughnessPacker::CanRead(*metallicBytes)) {
				WarnUnreadable(mesh, metallic->Path);
				metallicBytes = nullptr;
			}
			if (roughness && !MetallicRoughnessPacker::CanRead(*roughnessBytes)) {
				WarnUnreadable(mesh, roughness->Path);
				roughnessBytes = nullptr;
			}
			packed = MetallicRoughnessPacker::Pack(metallicBytes.get(), roughnessBytes.get());
			if (!packed) {
				// Còn ảnh đọc được mà vẫn không ghép được: quá lớn, hoặc không ghi được.
				if (metallicBytes || roughnessBytes) {
					mResult.Warn(
						std::format(
							"material '{}': its metallic and roughness maps can't be combined into one image of at "
							"most {} pixels on a side, so they are not used",
							mScene.mMaterials[mesh.mMaterialIndex]->GetName().C_Str(),
							MetallicRoughnessPacker::MaxSize
						)
					);
				}
				return image;
			}
		}

		const std::string source = std::format("metallic roughness image {}", mPackedImages.size() - 1);
		image.Texture = mResources->CreateTextureFromMemory(
			packed->data(), static_cast<unsigned int>(packed->size()), CoreEngine::TextureColorSpace::Linear, sampler
		);
		if (!image.Texture) {
			WarnUnreadable(mesh, source);
			return image;
		}
		image.HasMetallic = metallicBytes != nullptr;
		image.HasRoughness = roughnessBytes != nullptr;
		mResult.Textures.push_back({ image.Texture, source, packed, sampler });
		return image;
	} // NOLINT(clang-analyzer-cplusplus.NewDeleteLeaks): mResult.Textures còn giữ packed (shared_ptr)

	CoreEngine::ITexture* AssimpMaterialReader::LoadEmissiveTexture(
		const aiMesh& mesh, CoreEngine::TextureColorSpace colorSpace
	) {
		if (IsSwitchedOff(*mScene.mMaterials[mesh.mMaterialIndex], AI_MATKEY_USE_EMISSIVE_MAP)) return nullptr;
		CoreEngine::ITexture* texture = LoadTexture(mesh, aiTextureType_EMISSIVE, colorSpace);
		return texture ? texture : LoadTexture(mesh, aiTextureType_EMISSION_COLOR, colorSpace);
	}

	CoreEngine::ITexture* AssimpMaterialReader::LoadTexture(
		const aiMesh& mesh, aiTextureType type, CoreEngine::TextureColorSpace colorSpace
	) {
		const std::optional<Map> map = FindMap(mesh, type);
		return map ? LoadMap(mesh, *map, colorSpace) : nullptr;
	}

	std::optional<AssimpMaterialReader::Map> AssimpMaterialReader::FindMap(const aiMesh& mesh, aiTextureType type) {
		const aiMaterial* material = mScene.mMaterials[mesh.mMaterialIndex];
		if (material->GetTextureCount(type) == 0) return std::nullopt;

		aiString name;
		aiTextureMapMode wrap[3] = {
			aiTextureMapMode_Wrap, aiTextureMapMode_Wrap, aiTextureMapMode_Wrap
		}; // file không nêu thì lặp
		unsigned int coordinateSet = 0;
		if (material->GetTexture(type, 0, &name, nullptr, &coordinateSet, nullptr, nullptr, wrap) != AI_SUCCESS)
			return std::nullopt;
		if (!mResources) {
			IP_ENGINE_WARN(
				"AssimpMaterialReader::LoadTexture: No resource manager, texture '{}' skipped", name.C_Str()
			);
			return std::nullopt;
		}
		const std::string materialName = material->GetName().C_Str();
		// Chỉ báo khi mesh có bộ đó: không có thì số này là Assimp đoán, và bộ đang dùng là bộ duy nhất hợp lý.
		if (coordinateSet != GetCoordinateSet(&mesh) && mesh.HasTextureCoords(coordinateSet)) {
			mResult.Warn(
				std::format(
					"material '{}' has a texture on the coordinate set {}, drawn with the first one",
					materialName,
					coordinateSet
				)
			);
		}
		aiUVTransform placement;
		if (material->Get(AI_MATKEY_UVTRANSFORM(type, 0), placement) == AI_SUCCESS && !IsIdentity(placement)) {
			mResult.Warn(
				"material '" + materialName + "' has a texture that is moved, turned or scaled, which is ignored"
			);
		}

		Map map;
		map.Sampler.WrapSMethod = ToWrapMethod(wrap[0]);
		map.Sampler.WrapTMethod = ToWrapMethod(wrap[1]);
		map.Embedded = mScene.GetEmbeddedTexture(name.C_Str());
		if (!map.Embedded) {
			map.Path = TexturePathResolver::Resolve(PathFromUtf8(mDirectory), name.C_Str());
			return map;
		}
		if (map.Embedded->mHeight != 0) {
			mResult.Warn(
				std::format(
					"material '{}': the embedded image '{}' is not compressed, which is not supported",
					materialName,
					name.C_Str()
				)
			);
			return std::nullopt;
		}
		map.Path = name.C_Str();
		return map;
	}

	CoreEngine::ITexture* AssimpMaterialReader::LoadMap(
		const aiMesh& mesh, const Map& map, CoreEngine::TextureColorSpace colorSpace
	) {
		CoreEngine::ITexture* texture = nullptr;
		if (map.Embedded) {
			auto [entry, isNew] = mEmbeddedTextures.try_emplace({ map.Embedded, map.Sampler, colorSpace }, nullptr);
			if (isNew) {
				entry->second = mResources->CreateTextureFromMemory(
					reinterpret_cast<const unsigned char*>(map.Embedded->pcData),
					map.Embedded->mWidth,
					colorSpace,
					map.Sampler
				);
			}
			texture = entry->second;
		} else {
			texture = mResources->CreateTexture(map.Path, colorSpace, map.Sampler);
		}
		if (!texture) {
			WarnUnreadable(mesh, map.Path);
			return nullptr;
		}
		RecordTexture(texture, map.Embedded ? EmbeddedTextureSource(map.Path) : map.Path, map.Embedded, map.Sampler);
		return texture;
	}

	void AssimpMaterialReader::WarnUnreadable(const aiMesh& mesh, const std::string& path) {
		mResult.Warn(
			std::format(
				"material '{}': the image '{}' can't be read",
				mScene.mMaterials[mesh.mMaterialIndex]->GetName().C_Str(),
				path
			)
		);
	}

	void AssimpMaterialReader::RecordTexture(
		CoreEngine::ITexture* texture,
		const std::string& source,
		const aiTexture* embedded,
		const CoreEngine::TextureConfiguration& sampler
	) {
		ImportedTexture record{ texture, source, nullptr, sampler };
		for (const ImportedTexture& known : mResult.Textures) {
			if (known.Texture == texture) return;
			if (embedded && known.Source == source)
				record.EmbeddedBytes = known.EmbeddedBytes; // cùng ảnh, khác cách wrap
		}
		if (embedded && !record.EmbeddedBytes) {
			const auto* bytes = reinterpret_cast<const unsigned char*>(embedded->pcData);
			record.EmbeddedBytes = std::make_shared<const std::vector<unsigned char>>(bytes, bytes + embedded->mWidth);
		}
		mResult.Textures.push_back(std::move(record));
	}

	void AssimpMaterialReader::ReportSkippedMaps(const aiMaterial* material, bool isPbr) {
		const auto report = [&](aiTextureType type, const char* map) {
			if (material->GetTextureCount(type) == 0) return;
			mResult.Warn(std::format("material '{}' has {}, which is not read", material->GetName().C_Str(), map));
		};
		report(aiTextureType_OPACITY, "an opacity map");
		if (isPbr) report(aiTextureType_SPECULAR, "a specular map");

		if (HasMaxBumpMap(*material) && material->GetTextureCount(aiTextureType_NORMALS) == 0) {
			mResult.Warn(
				std::format(
					"material '{}' has a 3ds Max bump map, which may be a height map and is not read",
					material->GetName().C_Str()
				)
			);
		}

		aiString bump, normal; // rỗng khi không có
		material->GetTexture(aiTextureType_HEIGHT, 0, &bump);
		material->GetTexture(NormalMapType(*material), 0, &normal);
		if (bump != normal) report(aiTextureType_HEIGHT, "a bump map"); // cùng ảnh: đã đọc làm normal map
	}
}
