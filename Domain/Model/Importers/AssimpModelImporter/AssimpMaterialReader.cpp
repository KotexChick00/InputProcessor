#include "AssimpMaterialReader.hpp"
#include <Logger/Logger.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpCommon.hpp>
#include <Model/Importers/TexturePathResolver.hpp>
#include <Model/Utf8Path.hpp>
#include <assimp/GltfMaterial.h>
#include <assimp/ObjMaterial.h>
#include <format>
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

		bool IsIdentity(const aiUVTransform& transform) {
			return transform.mTranslation == aiVector2D(0.0f, 0.0f) && transform.mScaling == aiVector2D(1.0f, 1.0f)
				&& transform.mRotation == 0.0f;
		}

		// Màu phát sáng (đã mã hóa gamma) nhân cường độ, nếu file có. Màu đen mà có map thì lấy trắng, như map specular.
		glm::vec3 ReadEmissive(const aiMaterial* material, bool hasMap) {
			aiColor3D color(0.0f, 0.0f, 0.0f);
			material->Get(AI_MATKEY_COLOR_EMISSIVE, color);
			if (hasMap && color == aiColor3D(0.0f, 0.0f, 0.0f)) return glm::vec3(1.0f);
			float intensity = 1.0f;
			material->Get(AI_MATKEY_EMISSIVE_INTENSITY, intensity); // không có thì giữ 1
			return glm::vec3(color.r, color.g, color.b) * intensity;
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

		result.BaseColorTexture = LoadTexture(mesh, aiTextureType_BASE_COLOR, CoreEngine::TextureColorSpace::Linear);
		if (!result.BaseColorTexture)
			result.BaseColorTexture = LoadTexture(mesh, aiTextureType_DIFFUSE, CoreEngine::TextureColorSpace::Linear);
		ImportedPhong& phong = result.Shading.emplace<ImportedPhong>();
		phong.SpecularTexture = LoadTexture(mesh, aiTextureType_SPECULAR, CoreEngine::TextureColorSpace::Linear);
		ReadHighlight(material, phong);
		phong.EmissiveTexture = LoadTexture(mesh, aiTextureType_EMISSIVE, CoreEngine::TextureColorSpace::Linear);
		if (!phong.EmissiveTexture) {
			phong.EmissiveTexture =
				LoadTexture(mesh, aiTextureType_EMISSION_COLOR, CoreEngine::TextureColorSpace::Linear);
		}
		phong.Emissive = ReadEmissive(material, phong.EmissiveTexture != nullptr);
		result.NormalTexture = LoadTexture(mesh, aiTextureType_NORMALS, CoreEngine::TextureColorSpace::Linear);
		material->Get(AI_MATKEY_GLTF_TEXTURE_SCALE(aiTextureType_NORMALS, 0), result.NormalScale); // không có thì giữ 1
		if (mResources) ReportSkippedMaps(material);
		return result;
	}

	CoreEngine::ITexture* AssimpMaterialReader::LoadTexture(
		const aiMesh& mesh, aiTextureType type, CoreEngine::TextureColorSpace colorSpace
	) {
		const aiMaterial* material = mScene.mMaterials[mesh.mMaterialIndex];
		if (material->GetTextureCount(type) == 0) return nullptr;

		aiString name;
		aiTextureMapMode wrap[3] = {
			aiTextureMapMode_Wrap, aiTextureMapMode_Wrap, aiTextureMapMode_Wrap
		}; // file không nêu thì lặp
		unsigned int coordinateSet = 0;
		if (material->GetTexture(type, 0, &name, nullptr, &coordinateSet, nullptr, nullptr, wrap) != AI_SUCCESS)
			return nullptr;
		if (!mResources) {
			IP_ENGINE_WARN(
				"AssimpMaterialReader::LoadTexture: No resource manager, texture '{}' skipped", name.C_Str()
			);
			return nullptr;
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

		CoreEngine::TextureConfiguration configuration;
		configuration.WrapSMethod = ToWrapMethod(wrap[0]);
		configuration.WrapTMethod = ToWrapMethod(wrap[1]);
		CoreEngine::ITexture* texture = nullptr;
		std::string texturePath;
		std::string embeddedSource; // chỉ với ảnh nhúng
		const aiTexture* embedded = mScene.GetEmbeddedTexture(name.C_Str());
		if (embedded) {
			if (embedded->mHeight != 0) {
				mResult.Warn(
					std::format(
						"material '{}': the embedded image '{}' is not compressed, which is not supported",
						materialName,
						name.C_Str()
					)
				);
				return nullptr;
			}
			texturePath = name.C_Str();
			auto [entry, isNew] = mEmbeddedTextures.try_emplace({ embedded, configuration, colorSpace }, nullptr);
			if (isNew) {
				entry->second = mResources->CreateTextureFromMemory(
					reinterpret_cast<const unsigned char*>(embedded->pcData),
					embedded->mWidth,
					colorSpace,
					configuration
				);
			}
			texture = entry->second;
			embeddedSource = EmbeddedTextureSource(name.C_Str());
		} else {
			texturePath = TexturePathResolver::Resolve(PathFromUtf8(mDirectory), name.C_Str());
			texture = mResources->CreateTexture(texturePath, colorSpace, configuration);
		}
		if (!texture) {
			mResult.Warn(std::format("material '{}': the image '{}' can't be read", materialName, texturePath));
			return nullptr;
		}
		RecordTexture(texture, embeddedSource.empty() ? texturePath : embeddedSource, embedded, configuration);
		return texture;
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

	void AssimpMaterialReader::ReportSkippedMaps(const aiMaterial* material) {
		const auto report = [&](aiTextureType type, const char* map) {
			if (material->GetTextureCount(type) == 0) return;
			mResult.Warn(std::format("material '{}' has {}, which is not read", material->GetName().C_Str(), map));
		};
		report(aiTextureType_OPACITY, "an opacity map");

		aiString bump, normal; // rỗng khi không có
		material->GetTexture(aiTextureType_HEIGHT, 0, &bump);
		material->GetTexture(aiTextureType_NORMALS, 0, &normal);
		if (bump != normal) report(aiTextureType_HEIGHT, "a bump map"); // cùng ảnh: đã đọc làm normal map
	}
}
