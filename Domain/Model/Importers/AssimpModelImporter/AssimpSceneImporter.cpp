#include "AssimpSceneImporter.hpp"
#include <Logger/Logger.hpp>
#include <Model/Importers/TexturePathResolver.hpp>
#include <Model/Utf8Path.hpp>
#include <Systems/Renderer/Components/MeshTangentGenerator.hpp>
#include <assimp/GltfMaterial.h>
#include <assimp/commonMetaData.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <vector>

namespace Model {
	namespace {
		// Nhãn của ảnh nhúng trong file model (ImportedMaterial::DiffuseTextureSource): "embedded image 0" cho "*0" của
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

		// Rỗng nếu không đọc được.
		std::vector<unsigned char> ReadFileBytes(const std::string& path) {
			std::ifstream file(PathFromUtf8(path), std::ios::binary);
			return std::vector<unsigned char>(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
		}

		size_t CountNodes(const aiNode* node) {
			size_t count = 1;
			for (unsigned int i = 0; i < node->mNumChildren; i++) count += CountNodes(node->mChildren[i]);
			return count;
		}

		// Góc nón của spot trong aiLight giữ nguyên như trong file: glTF ghi nửa góc, FBX ghi cả góc (InnerAngle, OuterAngle).
		// Trả về hệ số đổi sang nửa góc.
		float ConeAngleToHalfAngle(const aiScene* scene) {
			aiString format;
			const bool isFbx = scene->mMetaData && scene->mMetaData->Get(AI_METADATA_SOURCE_FORMAT, format) && std::string(format.C_Str()).find("FBX") != std::string::npos;
			return isFbx ? 0.5f : 1.0f;
		}

		// nullopt: loại đèn không hỗ trợ (ambient, area).
		std::optional<LightType> ToLightType(aiLightSourceType type) {
			switch (type) {
			case aiLightSource_DIRECTIONAL: return LightType::Directional;
			case aiLightSource_POINT:       return LightType::Point;
			case aiLightSource_SPOT:        return LightType::Spot;
			default:                        return std::nullopt;
			}
		}

		// Đổi aiLight sang ImportedLight, áp `transform` lên vị trí/hướng. false nếu loại đèn không hỗ trợ (ReportSkippedParts đã báo).
		// node: node chứa đèn, trong scene.
		bool ConvertLight(const aiScene* scene, const aiLight* light, const aiNode* node, const aiMatrix4x4& transform, ImportedLight& result) {
			result.Name = light->mName.C_Str();
			const std::optional<LightType> type = ToLightType(light->mType);
			if (!type) return false;
			result.Type = *type;

			const aiVector3D position = transform * light->mPosition;
			aiVector3D direction = aiMatrix3x3(transform) * light->mDirection;
			if (direction.SquareLength() > 0.0f) direction.Normalize();
			else direction = aiVector3D(0.0f, 0.0f, -1.0f);

			result.Position = glm::vec3(position.x, position.y, position.z);
			result.Direction = glm::vec3(direction.x, direction.y, direction.z);
			result.Color = glm::vec3(light->mColorDiffuse.r, light->mColorDiffuse.g, light->mColorDiffuse.b);
			const float coneScale = ConeAngleToHalfAngle(scene);
			result.InnerConeAngle = light->mAngleInnerCone * coneScale;
			result.OuterConeAngle = light->mAngleOuterCone * coneScale;
			// aiLight không có chỗ cho `range` của glTF: Assimp để nó trong metadata của node.
			float range = 0.0f;
			if (node && node->mMetaData && node->mMetaData->Get("PBR_LightRange", range)) result.Range = range;
			return true;
		}

		// Ma trận toạ độ thế giới của node (cộng dồn từ gốc xuống).
		aiMatrix4x4 WorldMatrix(const aiNode* node) {
			aiMatrix4x4 world;
			for (; node; node = node->mParent) world = node->mTransformation * world;
			return world;
		}
	}

	AssimpSceneImporter::AssimpSceneImporter(CoreEngine::BaseResourceManager* resourceManager)
		: mResourceManager(resourceManager) {}

	std::unique_ptr<ImportedScene> AssimpSceneImporter::ImportScene(const char* file, size_t maxEntities) {
		mSampledTextures.clear(); // Con trỏ texture của Assimp thuộc scene của lần đọc này.
		if (!file || !*file) return nullptr;

		Assimp::Importer importer;
		const aiScene* scene = importer.ReadFile(
			file,
			aiProcess_Triangulate
			// Không dùng aiProcess_FlipUVs: Assimp dùng UV gốc dưới-trái (importer glTF của nó đã đảo V của file),
			// và OpenglTexture lật ảnh theo chiều dọc khi nạp, nên UV của Assimp khớp với ảnh trực tiếp.
			// Không dùng aiProcess_CalcTangentSpace: bitangent nó tính ngược chiều V (dấu này từng đổi giữa các bản Assimp),
			// normal map sẽ bị lật trục Y. Mesh không có tangent trong file dùng MeshTangentGenerator (xem ProcessMesh).
			| aiProcess_GenNormals
			// Độ dài trong engine là mét. FBX ghi 1 đơn vị của nó bằng mấy cm (UnitScaleFactor, thường là 1): bước này nhân đỉnh và
			// vị trí node với số đó / 100. Các định dạng khác không đổi: glTF luôn là mét, COLLADA đã được Assimp đổi ở node gốc,
			// còn OBJ, STL, PLY, 3DS không ghi đơn vị nên 1 đơn vị của chúng là 1 m.
			| aiProcess_GlobalScale
		);
		if (!scene || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE) || !scene->mRootNode) {
			IP_ENGINE_ERROR("AssimpSceneImporter::ImportScene: Failed to load model '{}': {}", file, importer.GetErrorString());
			return nullptr;
		}

		const std::string directory = PathToUtf8(PathFromUtf8(file).parent_path());
		mResult = std::make_unique<ImportedScene>();
		ReportSkippedParts(scene);

		// Mỗi node 1 entity, mỗi mesh/đèn có thể cần thêm 1 node con (xem ModelNodeBuilder).
		const size_t entityCount = CountNodes(scene->mRootNode) + scene->mNumMeshes + scene->mNumLights;
		if (entityCount > maxEntities) {
			mResult->Warn(
				std::format(
					"it needs up to {} entities (limit {}), so it is merged into one node", entityCount, maxEntities
				)
			);
			Flatten(scene, directory);
		} else {
			ProcessNode(scene->mRootNode, -1, scene, directory);
		}

		for (const std::string& warning : mResult->Warnings)
			IP_ENGINE_WARN("AssimpSceneImporter::ImportScene: '{}': {}", file, warning);
		IP_ENGINE_DEBUG(
			"AssimpSceneImporter::ImportScene: Read {} nodes, {} meshes from '{}'",
			mResult->Nodes.size(),
			mResult->CountMeshes(),
			file
		);
		return std::move(mResult);
	}

	void AssimpSceneImporter::ProcessNode(
		const aiNode* node, int parent, const aiScene* scene, const std::string& directory
	) {
		ImportedNode imported;
		imported.Name = node->mName.C_Str();
		imported.Parent = parent;

		// Tách TRS; nếu ghép lại không khớp ma trận gốc thì có shear (bị bỏ).
		aiVector3D scaling, position;
		aiQuaternion rotation;
		node->mTransformation.Decompose(scaling, rotation, position);
		imported.Position = glm::vec3(position.x, position.y, position.z);
		imported.Rotation = glm::quat(rotation.w, rotation.x, rotation.y, rotation.z);
		imported.Scale = glm::vec3(scaling.x, scaling.y, scaling.z);
		const aiMatrix4x4 recomposed(scaling, rotation, position);
		for (unsigned int row = 0; row < 4 && !imported.HasShear; row++) {
			for (unsigned int column = 0; column < 4; column++) {
				const float expected = node->mTransformation[row][column];
				if (std::fabs(recomposed[row][column] - expected) > 1e-4f * std::max(1.0f, std::fabs(expected))) {
					imported.HasShear = true;
					break;
				}
			}
		}
		if (imported.HasShear) mResult->Warn("node '" + imported.Name + "' has a shear, which is dropped");

		for (unsigned int i = 0; i < node->mNumMeshes; i++) {
			ImportedMesh mesh;
			if (ProcessMesh(scene->mMeshes[node->mMeshes[i]], aiMatrix4x4(), scene, directory, mesh)) imported.Meshes.push_back(std::move(mesh));
		}

		// Đèn thuộc node đầu tiên trùng tên (cách Assimp tra cứu).
		for (unsigned int i = 0; i < scene->mNumLights; i++) {
			const aiLight* light = scene->mLights[i];
			if (scene->mRootNode->FindNode(light->mName) != node) continue;
			ImportedLight converted;
			if (ConvertLight(scene, light, node, aiMatrix4x4(), converted)) imported.Lights.push_back(std::move(converted));
		}

		const int index = static_cast<int>(mResult->Nodes.size());
		mResult->Nodes.push_back(std::move(imported));
		for (unsigned int i = 0; i < node->mNumChildren; i++) {
			ProcessNode(node->mChildren[i], index, scene, directory);
		}
	}

	void AssimpSceneImporter::Flatten(const aiScene* scene, const std::string& directory) {
		ImportedNode flat;
		flat.Name = scene->mRootNode->mName.C_Str();

		// Mọi mesh của cây, đỉnh theo toạ độ thế giới.
		std::vector<const aiNode*> stack{ scene->mRootNode };
		while (!stack.empty()) {
			const aiNode* node = stack.back();
			stack.pop_back();
			const aiMatrix4x4 world = WorldMatrix(node);
			for (unsigned int i = 0; i < node->mNumMeshes; i++) {
				ImportedMesh mesh;
				if (ProcessMesh(scene->mMeshes[node->mMeshes[i]], world, scene, directory, mesh)) flat.Meshes.push_back(std::move(mesh));
			}
			for (unsigned int i = node->mNumChildren; i > 0; i--) stack.push_back(node->mChildren[i - 1]);
		}

		for (unsigned int i = 0; i < scene->mNumLights; i++) {
			const aiLight* light = scene->mLights[i];
			const aiNode* node = scene->mRootNode->FindNode(light->mName);
			ImportedLight converted;
			if (ConvertLight(scene, light, node, WorldMatrix(node), converted)) flat.Lights.push_back(std::move(converted));
		}

		mResult->Nodes.push_back(std::move(flat));
		mResult->Flattened = true;
	}

	void AssimpSceneImporter::ReportSkippedParts(const aiScene* scene) {
		if (scene->HasAnimations()) mResult->Warn(std::format("{} animation(s) are not read", scene->mNumAnimations));
		if (scene->HasCameras()) mResult->Warn(std::format("{} camera(s) are not read", scene->mNumCameras));
		unsigned int skinnedMeshCount = 0;
		for (unsigned int i = 0; i < scene->mNumMeshes; i++) {
			const aiMesh* mesh = scene->mMeshes[i];
			if (mesh->HasBones()) skinnedMeshCount++;
			if (mesh->mNumAnimMeshes > 0)
				mResult->Warn(std::format("mesh '{}' has morph targets, which are not read", mesh->mName.C_Str()));
		}
		if (skinnedMeshCount > 0) {
			mResult->Warn(
				std::format("the skin of {} mesh(es) is not read, they stay in their bind pose", skinnedMeshCount)
			);
		}
		for (unsigned int i = 0; i < scene->mNumLights; i++) {
			const aiLight* light = scene->mLights[i];
			if (!ToLightType(light->mType)) {
				mResult->Warn(
					std::format(
						"light '{}' is neither directional, point nor spot and is not read", light->mName.C_Str()
					)
				);
			}
		}
	}

	bool AssimpSceneImporter::ProcessMesh(const aiMesh* mesh, const aiMatrix4x4& transform, const aiScene* scene, const std::string& directory, ImportedMesh& result) {
		result.Name = mesh->mName.C_Str();

		// Renderer chỉ vẽ tam giác, còn aiProcess_Triangulate giữ nguyên điểm (mặt 1 đỉnh) và đường (2 đỉnh): bỏ các mặt đó.
		// Không dùng aiProcess_SortByPType: nó báo lỗi cả file khi có một mesh rỗng.
		std::vector<bool> used(mesh->mNumVertices, false);
		unsigned int triangleCount = 0;
		for (unsigned int i = 0; i < mesh->mNumFaces; i++) {
			const aiFace& face = mesh->mFaces[i];
			if (face.mNumIndices != 3) continue;
			triangleCount++;
			for (unsigned int j = 0; j < 3; j++) used[face.mIndices[j]] = true;
		}
		if (triangleCount == 0) {
			mResult->Warn(
				"mesh '" + result.Name + "' has no triangles (points and lines are not drawn) and is skipped"
			);
			return false;
		}
		if (triangleCount < mesh->mNumFaces)
			mResult->Warn("mesh '" + result.Name + "' has points or lines, which are not drawn");

		aiMatrix3x3 normalMatrix = aiMatrix3x3(transform);
		normalMatrix.Inverse().Transpose();

		CoreEngine::MeshData& data = result.Data;
		const bool hasUvs = mesh->mTextureCoords[0] != nullptr;
		result.HasVertexColors = mesh->HasVertexColors(0);
		data.Positions.reserve(mesh->mNumVertices);
		std::vector<unsigned int> newIndices(mesh->mNumVertices, 0);
		for (unsigned int i = 0; i < mesh->mNumVertices; i++) {
			// Đỉnh riêng của điểm/đường: normal của nó là NaN, và nó làm khung bao rộng hơn phần được vẽ.
			if (!used[i]) continue;
			newIndices[i] = static_cast<unsigned int>(data.Positions.size());
			const aiVector3D position = transform * mesh->mVertices[i];
			data.Positions.emplace_back(position.x, position.y, position.z);

			if (mesh->HasNormals()) {
				aiVector3D normal = normalMatrix * mesh->mNormals[i];
				normal.Normalize();
				data.Normals.emplace_back(normal.x, normal.y, normal.z);
			}
			if (mesh->HasTangentsAndBitangents()) { // chỉ khi file có sẵn
				aiVector3D tangent = aiMatrix3x3(transform) * mesh->mTangents[i];
				tangent.Normalize();
				const aiVector3D bitangent = aiMatrix3x3(transform) * mesh->mBitangents[i];
				const float side = (normalMatrix * mesh->mNormals[i] ^ tangent) * bitangent < 0.0f ? -1.0f : 1.0f;
				data.Tangents.emplace_back(tangent.x, tangent.y, tangent.z, side);
			}
			if (hasUvs) {
				data.TextureCoordinates.emplace_back(mesh->mTextureCoords[0][i].x, mesh->mTextureCoords[0][i].y);
			}
			if (result.HasVertexColors) {
				const aiColor4D& color = mesh->mColors[0][i];
				data.Colors.emplace_back(color.r, color.g, color.b, color.a);
			}
		}

		// transform có scale âm lật mặt tam giác: đảo thứ tự đỉnh để mặt trước vẫn là mặt trước.
		const bool mirrored = aiMatrix3x3(transform).Determinant() < 0.0f;
		for (unsigned int i = 0; i < mesh->mNumFaces; i++) {
			const aiFace& face = mesh->mFaces[i];
			if (face.mNumIndices != 3) continue;
			for (unsigned int j = 0; j < 3; j++) data.Indices.push_back(newIndices[face.mIndices[mirrored ? 2 - j : j]]);
		}

		// Tính cả khi vật liệu không có normal map: Editor có thể gán sau. Mesh thiếu UV thì không có tangent.
		if (data.Tangents.empty()) CoreEngine::MeshTangentGenerator::Generate(data);

		result.Material = ProcessMaterial(scene->mMaterials[mesh->mMaterialIndex], scene, directory);
		return true;
	}

	ImportedMaterial AssimpSceneImporter::ProcessMaterial(const aiMaterial* material, const aiScene* scene, const std::string& directory) {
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

		result.DiffuseTexture = LoadTexture(material, aiTextureType_BASE_COLOR, scene, directory, result.DiffuseTextureSource);
		if (!result.DiffuseTexture) result.DiffuseTexture = LoadTexture(material, aiTextureType_DIFFUSE, scene, directory, result.DiffuseTextureSource);
		result.SpecularTexture = LoadTexture(material, aiTextureType_SPECULAR, scene, directory, result.SpecularTextureSource);
		result.NormalTexture = LoadTexture(material, aiTextureType_NORMALS, scene, directory, result.NormalTextureSource);
		material->Get(AI_MATKEY_GLTF_TEXTURE_SCALE(aiTextureType_NORMALS, 0), result.NormalScale); // không có thì giữ 1
		return result;
	}

	CoreEngine::ITexture* AssimpSceneImporter::LoadTexture(const aiMaterial* material, aiTextureType type, const aiScene* scene, const std::string& directory, std::string& source) {
		source.clear();
		if (material->GetTextureCount(type) == 0) return nullptr;

		aiString name;
		aiTextureMapMode wrap[3] = { aiTextureMapMode_Wrap, aiTextureMapMode_Wrap, aiTextureMapMode_Wrap }; // file không nêu thì lặp
		unsigned int coordinateSet = 0;
		if (material->GetTexture(type, 0, &name, nullptr, &coordinateSet, nullptr, nullptr, wrap) != AI_SUCCESS)
			return nullptr;
		if (!mResourceManager) {
			IP_ENGINE_WARN("AssimpSceneImporter::LoadTexture: No resource manager, texture '{}' skipped", name.C_Str());
			return nullptr;
		}
		const std::string materialName = material->GetName().C_Str();
		if (coordinateSet != 0) {
			mResult->Warn(
				std::format(
					"material '{}' has a texture on the coordinate set {}, drawn with the first one",
					materialName,
					coordinateSet
				)
			);
		}
		aiUVTransform placement;
		if (material->Get(AI_MATKEY_UVTRANSFORM(type, 0), placement) == AI_SUCCESS && !IsIdentity(placement)) {
			mResult->Warn(
				"material '" + materialName + "' has a texture that is moved, turned or scaled, which is ignored"
			);
		}

		CoreEngine::TextureConfiguration configuration;
		configuration.WrapSMethod = ToWrapMethod(wrap[0]);
		configuration.WrapTMethod = ToWrapMethod(wrap[1]);
		// create chỉ được gọi khi cặp (ảnh, wrap) này chưa có texture.
		const auto getSampled = [&](const aiTexture* embedded, const std::string& path, const auto& create) {
			auto [entry, inserted] = mSampledTextures.try_emplace({ embedded, path, configuration.WrapSMethod, configuration.WrapTMethod }, nullptr);
			if (inserted) {
				entry->second = create();
				if (entry->second) entry->second->Config(configuration);
			}
			return entry->second;
		};

		CoreEngine::ITexture* texture = nullptr;
		std::string texturePath;
		std::string embeddedSource; // chỉ với ảnh nhúng
		const aiTexture* embedded = scene->GetEmbeddedTexture(name.C_Str());
		if (embedded) {
			if (embedded->mHeight != 0) {
				mResult->Warn(
					std::format(
						"material '{}': the embedded image '{}' is not compressed, which is not supported",
						materialName,
						name.C_Str()
					)
				);
				return nullptr;
			}
			texturePath = name.C_Str();
			texture = getSampled(embedded, std::string(), [&] {
				return mResourceManager->CreateTextureFromMemory(reinterpret_cast<const unsigned char*>(embedded->pcData), embedded->mWidth);
			});
			embeddedSource = EmbeddedTextureSource(name.C_Str());
		} else {
			texturePath = TexturePathResolver::Resolve(PathFromUtf8(directory), name.C_Str());
			if (configuration.WrapSMethod == CoreEngine::WrapMethod::Repeat && configuration.WrapTMethod == CoreEngine::WrapMethod::Repeat) {
				texture = mResourceManager->CreateTexture(texturePath);
			} else {
				// CreateTexture dùng chung một texture cho mỗi đường dẫn (cả với Editor): đổi wrap của nó sẽ đổi mọi nơi khác.
				texture = getSampled(nullptr, texturePath, [&] {
					const std::vector<unsigned char> bytes = ReadFileBytes(texturePath);
					return mResourceManager->CreateTextureFromMemory(bytes.data(), static_cast<unsigned int>(bytes.size()));
				});
			}
		}
		if (!texture) {
			mResult->Warn(std::format("material '{}': the image '{}' can't be read", materialName, texturePath));
			return nullptr;
		}
		source = embeddedSource.empty() ? texturePath : embeddedSource;
		RecordTexture(texture, source, embedded, configuration);
		return texture;
	}

	void AssimpSceneImporter::RecordTexture(CoreEngine::ITexture* texture, const std::string& source, const aiTexture* embedded, const CoreEngine::TextureConfiguration& sampler) {
		ImportedTexture record{ texture, source, nullptr, sampler };
		for (const ImportedTexture& known : mResult->Textures) {
			if (known.Texture == texture) return;
			if (embedded && known.Source == source) record.EmbeddedBytes = known.EmbeddedBytes; // cùng ảnh, khác cách wrap
		}
		if (embedded && !record.EmbeddedBytes) {
			const auto* bytes = reinterpret_cast<const unsigned char*>(embedded->pcData);
			record.EmbeddedBytes = std::make_shared<const std::vector<unsigned char>>(bytes, bytes + embedded->mWidth);
		}
		mResult->Textures.push_back(std::move(record));
	}
}
