#include "AssimpSceneImporter.hpp"
#include <Logger/Logger.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpAnimationReader.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpCameraReader.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpCommon.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpMaterialReader.hpp>
#include <Model/Importers/AssimpModelImporter/AssimpSkinReader.hpp>
#include <Model/Utf8Path.hpp>
#include <Systems/Renderer/Components/MeshTangentGenerator.hpp>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <optional>
#include <vector>

namespace Model {
	namespace {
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
		AssimpMaterialReader materials(mResourceManager, *scene, directory, *mResult);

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
			Flatten(scene, materials);
		} else {
			const NodeIndices nodes = IndexNodes(*scene->mRootNode);
			AssimpSkinReader skins(nodes, *mResult);
			ProcessNode(scene->mRootNode, -1, scene, materials, skins);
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
		const aiNode* node, int parent, const aiScene* scene, AssimpMaterialReader& materials, AssimpSkinReader& skins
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
			if (ProcessMesh(scene->mMeshes[node->mMeshes[i]], aiMatrix4x4(), materials, &skins, mesh))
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
			ProcessNode(node->mChildren[i], index, scene, materials, skins);
		}
	}

	void AssimpSceneImporter::Flatten(const aiScene* scene, AssimpMaterialReader& materials) {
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
				if (ProcessMesh(scene->mMeshes[node->mMeshes[i]], world, materials, nullptr, mesh))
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
		AssimpMaterialReader& materials,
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

		result.Material = materials.Read(*mesh);
		return true;
	}
}
