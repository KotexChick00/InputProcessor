#include "AssimpSceneImporter.hpp"
#include <Logger/Logger.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpAnimationReader.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpCameraReader.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpCommon.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpSkinReader.hpp>
#include <Model/Importers/TexturePathResolver.hpp>
#include <Model/Utf8Path.hpp>
#include <Systems/Renderer/Components/MeshTangentGenerator.hpp>
#include <assimp/GltfMaterial.h>
#include <assimp/ObjMaterial.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <optional>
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

		// Bộ UV mà mesh được vẽ bằng: bộ đầu tiên có dữ liệu. COLLADA đánh số bộ theo file nên bộ 0 có thể trống.
		unsigned int GetCoordinateSet(const aiMesh* mesh) {
			for (unsigned int i = 0; i < AI_MAX_NUMBER_OF_TEXTURECOORDS; i++) {
				if (mesh->HasTextureCoords(i)) return i;
			}
			return 0;
		}

		size_t CountNodes(const aiNode* node) {
			size_t count = 1;
			for (unsigned int i = 0; i < node->mNumChildren; i++) count += CountNodes(node->mChildren[i]);
			return count;
		}

		// Góc nón của spot trong aiLight giữ nguyên như trong file: glTF ghi nửa góc, FBX ghi cả góc (InnerAngle, OuterAngle).
		// Trả về hệ số đổi sang nửa góc.
		float ConeAngleToHalfAngle(const aiScene* scene) {
			return IsFbx(*scene) ? 0.5f : 1.0f;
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
		mEmbeddedTextures.clear(); // Con trỏ texture của Assimp thuộc scene của lần đọc này.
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
		const size_t entityCount =
			CountNodes(scene->mRootNode) + scene->mNumMeshes + scene->mNumLights + scene->mNumCameras;
		if (entityCount > maxEntities) {
			mResult->Warn(
				std::format(
					"it needs up to {} entities (limit {}), so it is merged into one node", entityCount, maxEntities
				)
			);
			if (scene->HasCameras()) {
				mResult->Warn(
					std::format("{} camera(s) are not read, because the nodes are merged into one", scene->mNumCameras)
				);
			}
			if (scene->HasAnimations()) {
				mResult->Warn(
					std::format(
						"{} animation(s) are not read, because the nodes are merged into one", scene->mNumAnimations
					)
				);
			}
			const auto skinCount = std::count_if(
				scene->mMeshes, scene->mMeshes + scene->mNumMeshes, [](const aiMesh* mesh) { return mesh->HasBones(); }
			);
			if (skinCount > 0) {
				mResult->Warn(std::format("{} skin(s) are not read, because the nodes are merged into one", skinCount));
			}
			Flatten(scene, directory);
		} else {
			const NodeIndices nodes = IndexNodes(*scene->mRootNode);
			AssimpSkinReader skins(nodes, *mResult);
			ProcessNode(scene->mRootNode, -1, scene, directory, skins);
			// Sau ProcessNode: camera và animation trỏ tới node đã có.
			AssimpCameraReader::Read(*scene, nodes, *mResult);
			AssimpAnimationReader::Read(*scene, nodes, *mResult);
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
		const aiNode* node, int parent, const aiScene* scene, const std::string& directory, AssimpSkinReader& skins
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
		imported.HasShear =
			IsShearDropped(ToGlm(node->mTransformation), ToGlm(aiMatrix4x4(scaling, rotation, position)));
		if (imported.HasShear) mResult->Warn("node '" + imported.Name + "' has a shear, which is dropped");

		for (unsigned int i = 0; i < node->mNumMeshes; i++) {
			ImportedMesh mesh;
			if (ProcessMesh(scene->mMeshes[node->mMeshes[i]], aiMatrix4x4(), scene, directory, &skins, mesh))
				imported.Meshes.push_back(std::move(mesh));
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
			ProcessNode(node->mChildren[i], index, scene, directory, skins);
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
				if (ProcessMesh(scene->mMeshes[node->mMeshes[i]], world, scene, directory, nullptr, mesh))
					flat.Meshes.push_back(std::move(mesh));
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
		for (unsigned int i = 0; i < scene->mNumMeshes; i++) {
			const aiMesh* mesh = scene->mMeshes[i];
			if (mesh->mNumAnimMeshes > 0)
				mResult->Warn(std::format("mesh '{}' has morph targets, which are not read", mesh->mName.C_Str()));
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

	bool AssimpSceneImporter::ProcessMesh(
		const aiMesh* mesh,
		const aiMatrix4x4& transform,
		const aiScene* scene,
		const std::string& directory,
		AssimpSkinReader* skins,
		ImportedMesh& result
	) {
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
		const aiVector3D* const uvs = mesh->mTextureCoords[GetCoordinateSet(mesh)]; // nullptr khi mesh không có UV
		result.HasVertexColors = mesh->HasVertexColors(0);
		std::vector<glm::vec4> joints, weights; // theo đỉnh của aiMesh, rỗng khi mesh không theo skin nào
		if (skins) result.Skin = skins->Read(*mesh, joints, weights);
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
			if (uvs) {
				data.TextureCoordinates.emplace_back(uvs[i].x, uvs[i].y);
			}
			if (result.HasVertexColors) {
				const aiColor4D& color = mesh->mColors[0][i];
				data.Colors.emplace_back(color.r, color.g, color.b, color.a);
			}
			if (result.Skin >= 0) {
				data.JointIndices.push_back(joints[i]);
				data.JointWeights.push_back(weights[i]);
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

		result.Material = ProcessMaterial(mesh, scene, directory);
		return true;
	}

	ImportedMaterial AssimpSceneImporter::ProcessMaterial(
		const aiMesh* mesh, const aiScene* scene, const std::string& directory
	) {
		const aiMaterial* material = scene->mMaterials[mesh->mMaterialIndex];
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

		result.BaseColorTexture = LoadTexture(mesh, aiTextureType_BASE_COLOR, scene, directory);
		if (!result.BaseColorTexture)
			result.BaseColorTexture = LoadTexture(mesh, aiTextureType_DIFFUSE, scene, directory);
		ImportedPhong& phong = result.Shading.emplace<ImportedPhong>();
		phong.SpecularTexture = LoadTexture(mesh, aiTextureType_SPECULAR, scene, directory);
		ReadHighlight(material, phong);
		result.NormalTexture = LoadTexture(mesh, aiTextureType_NORMALS, scene, directory);
		material->Get(AI_MATKEY_GLTF_TEXTURE_SCALE(aiTextureType_NORMALS, 0), result.NormalScale); // không có thì giữ 1
		if (mResourceManager) ReportSkippedMaps(material);
		aiColor3D emissive;
		if (material->Get(AI_MATKEY_COLOR_EMISSIVE, emissive) == AI_SUCCESS && !emissive.IsBlack()
			&& material->GetTextureCount(aiTextureType_EMISSIVE) == 0) { // có map thì ReportSkippedMaps báo
			mResult->Warn(
				std::format("material '{}' has an emissive color, which is not read", material->GetName().C_Str())
			);
		}
		return result;
	}

	CoreEngine::ITexture* AssimpSceneImporter::LoadTexture(
		const aiMesh* mesh, aiTextureType type, const aiScene* scene, const std::string& directory
	) {
		const aiMaterial* material = scene->mMaterials[mesh->mMaterialIndex];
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
		// Chỉ báo khi mesh có bộ đó: không có thì số này là Assimp đoán, và bộ đang dùng là bộ duy nhất hợp lý.
		if (coordinateSet != GetCoordinateSet(mesh) && mesh->HasTextureCoords(coordinateSet)) {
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
			auto [entry, isNew] = mEmbeddedTextures.try_emplace({ embedded, configuration }, nullptr);
			if (isNew) {
				entry->second = mResourceManager->CreateTextureFromMemory(
					reinterpret_cast<const unsigned char*>(embedded->pcData),
					embedded->mWidth,
					CoreEngine::TextureColorSpace::Linear,
					configuration
				);
			}
			texture = entry->second;
			embeddedSource = EmbeddedTextureSource(name.C_Str());
		} else {
			texturePath = TexturePathResolver::Resolve(PathFromUtf8(directory), name.C_Str());
			texture =
				mResourceManager->CreateTexture(texturePath, CoreEngine::TextureColorSpace::Linear, configuration);
		}
		if (!texture) {
			mResult->Warn(std::format("material '{}': the image '{}' can't be read", materialName, texturePath));
			return nullptr;
		}
		RecordTexture(texture, embeddedSource.empty() ? texturePath : embeddedSource, embedded, configuration);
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

	void AssimpSceneImporter::ReportSkippedMaps(const aiMaterial* material) {
		const auto report = [&](aiTextureType type, const char* map) {
			if (material->GetTextureCount(type) == 0) return;
			mResult->Warn(std::format("material '{}' has {}, which is not read", material->GetName().C_Str(), map));
		};
		report(aiTextureType_OPACITY, "an opacity map");
		report(aiTextureType_EMISSIVE, "an emissive map");

		aiString bump, normal; // rỗng khi không có
		material->GetTexture(aiTextureType_HEIGHT, 0, &bump);
		material->GetTexture(aiTextureType_NORMALS, 0, &normal);
		if (bump != normal) report(aiTextureType_HEIGHT, "a bump map"); // cùng ảnh: đã đọc làm normal map
	}
}
