#include "AssimpSceneImporter.hpp"
#include <Logger/Logger.hpp>
#include <Systems/Renderer/Components/MeshTangentGenerator.hpp>
#include <assimp/GltfMaterial.h>
#include <assimp/commonMetaData.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

namespace Model {
	namespace {
		// Trên Windows, path(std::string) dùng bảng mã ANSI: dùng UTF-8 để tên có tiếng Việt không bị sai.
		std::filesystem::path PathFromUtf8(const std::string& text) {
			return std::filesystem::path(std::u8string(text.begin(), text.end()));
		}

		std::string PathToUtf8(const std::filesystem::path& path) {
			const std::u8string text = path.generic_u8string();
			return std::string(text.begin(), text.end());
		}

		// Nhãn của ảnh nhúng trong file model (ImportedMaterial::DiffuseTextureSource): "embedded image 0" cho "*0" của
		// glTF/GLB. Không chứa ký tự cấm trong tên file (\ / : * ? " < > |): ô chọn file của Editor từ chối chúng.
		std::string EmbeddedTextureSource(const std::string& name) {
			std::string label = !name.empty() && name[0] == '*' ? name.substr(1) : name;
			for (char& character : label) {
				if (std::string("\\/:*?\"<>|").find(character) != std::string::npos) character = '_';
			}
			return "embedded image " + label;
		}

		// Đường dẫn texture trong file có thể gãy (FBX hay ghi đường dẫn tuyệt đối trên máy tác giả): thử đường dẫn
		// gốc (tương đối so với thư mục model), rồi chỉ tên file ngay cạnh model, rồi trong thư mục "textures".
		// Không file nào tồn tại thì trả về đường dẫn gốc để lời cảnh báo nêu đúng thứ file yêu cầu.
		std::string ResolveTexturePath(const std::string& directory, const std::string& name) {
			const std::filesystem::path base = PathFromUtf8(directory);
			const std::filesystem::path original = base / PathFromUtf8(name);
			std::error_code error;
			if (std::filesystem::exists(original, error)) return PathToUtf8(original);

			const size_t cut = name.find_last_of("/\\");
			const std::string fileName = cut == std::string::npos ? name : name.substr(cut + 1);
			for (const std::filesystem::path& candidate : { base / PathFromUtf8(fileName), base / "textures" / PathFromUtf8(fileName) }) {
				if (std::filesystem::exists(candidate, error)) return PathToUtf8(candidate);
			}
			return PathToUtf8(original);
		}

		CoreEngine::WrapMethod ToWrapMethod(aiTextureMapMode mode) {
			switch (mode) {
			case aiTextureMapMode_Clamp:  return CoreEngine::WrapMethod::ClampToEdge;
			case aiTextureMapMode_Mirror: return CoreEngine::WrapMethod::MirroedRepeat;
			default:                      return CoreEngine::WrapMethod::Repeat;
			}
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

		// Đổi aiLight sang ImportedLight, áp `transform` lên vị trí/hướng. false nếu loại đèn không hỗ trợ.
		// node: node chứa đèn, trong scene.
		bool ConvertLight(const aiScene* scene, const aiLight* light, const aiNode* node, const aiMatrix4x4& transform, ImportedLight& result) {
			result.Name = light->mName.C_Str();
			switch (light->mType) {
			case aiLightSource_DIRECTIONAL: result.Type = LightType::Directional; break;
			case aiLightSource_POINT:       result.Type = LightType::Point; break;
			case aiLightSource_SPOT:        result.Type = LightType::Spot; break;
			default:
				IP_ENGINE_WARN("AssimpSceneImporter: Unsupported light type {} for '{}', skip", static_cast<int>(light->mType), result.Name);
				return false;
			}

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
		auto result = std::make_unique<ImportedScene>();

		// Mỗi node 1 entity, mỗi mesh/đèn có thể cần thêm 1 node con (xem ModelNodeBuilder).
		const size_t entityCount = CountNodes(scene->mRootNode) + scene->mNumMeshes + scene->mNumLights;
		if (entityCount > maxEntities) {
			IP_ENGINE_WARN("AssimpSceneImporter::ImportScene: '{}' needs up to {} entities (limit {}), flattening into one node", file, entityCount, maxEntities);
			Flatten(scene, directory, *result);
			return result;
		}

		ProcessNode(scene->mRootNode, -1, scene, directory, *result);
		IP_ENGINE_DEBUG("AssimpSceneImporter::ImportScene: Read {} nodes, {} meshes from '{}'", result->Nodes.size(), result->CountMeshes(), file);
		return result;
	}

	void AssimpSceneImporter::ProcessNode(const aiNode* node, int parent, const aiScene* scene, const std::string& directory, ImportedScene& result) {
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
		if (imported.HasShear) {
			IP_ENGINE_WARN("AssimpSceneImporter: Node '{}' has a shear that a TRS transform can't hold, shear dropped", imported.Name);
		}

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

		const int index = static_cast<int>(result.Nodes.size());
		result.Nodes.push_back(std::move(imported));
		for (unsigned int i = 0; i < node->mNumChildren; i++) {
			ProcessNode(node->mChildren[i], index, scene, directory, result);
		}
	}

	void AssimpSceneImporter::Flatten(const aiScene* scene, const std::string& directory, ImportedScene& result) {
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

		result.Nodes.push_back(std::move(flat));
		result.Flattened = true;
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
			IP_ENGINE_WARN("AssimpSceneImporter: Mesh '{}' has no triangles (points and lines are not supported), skip", result.Name);
			return false;
		}
		if (triangleCount < mesh->mNumFaces) {
			IP_ENGINE_WARN("AssimpSceneImporter: Mesh '{}' has {} points or lines (not supported), skip them", result.Name, mesh->mNumFaces - triangleCount);
		}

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
		if (material->GetTexture(type, 0, &name, nullptr, nullptr, nullptr, nullptr, wrap) != AI_SUCCESS) return nullptr;
		if (!mResourceManager) {
			IP_ENGINE_WARN("AssimpSceneImporter::LoadTexture: No resource manager, texture '{}' skipped", name.C_Str());
			return nullptr;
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
		if (const aiTexture* embedded = scene->GetEmbeddedTexture(name.C_Str())) {
			if (embedded->mHeight != 0) {
				IP_ENGINE_WARN("AssimpSceneImporter::LoadTexture: Uncompressed embedded texture '{}' is not supported", name.C_Str());
				return nullptr;
			}
			texturePath = name.C_Str();
			texture = getSampled(embedded, std::string(), [&] {
				return mResourceManager->CreateTextureFromMemory(reinterpret_cast<const unsigned char*>(embedded->pcData), embedded->mWidth);
			});
			embeddedSource = EmbeddedTextureSource(name.C_Str());
		} else {
			texturePath = ResolveTexturePath(directory, name.C_Str());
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
			IP_ENGINE_WARN("AssimpSceneImporter::LoadTexture: Failed to load texture '{}'", texturePath);
			return nullptr;
		}
		source = embeddedSource.empty() ? texturePath : embeddedSource;
		return texture;
	}
}
