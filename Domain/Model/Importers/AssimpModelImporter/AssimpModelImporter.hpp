#pragma once
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <Model/Importers/IModelImporter.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>

namespace Model {


	class AssimpModelImporter : public IModelImporter {
	public:
		explicit AssimpModelImporter(CoreEngine::BaseResourceManager* resourceManager);
		std::unique_ptr<RenderModel> Import(const char* file) override;
		~AssimpModelImporter() override = default;

	private:
		void ProcessNode(aiNode* node, const aiScene* scene, std::vector<Mesh>& outMeshes, const aiMatrix4x4& parentTransform, const std::string& directory);
		Mesh ProcessMesh(aiMesh* mesh, const aiScene* scene, const aiMatrix4x4& transform, const std::string& directory);
		IMaterial* ProcessMaterial(aiMaterial* material, const aiScene* scene, const std::string& directory);
		std::vector<CoreEngine::ITexture*> LoadMaterialTextures(aiMaterial* material, aiTextureType type, const aiScene* scene, const std::string& directory);

	private:
		CoreEngine::BaseResourceManager* mResourceManager;
		std::unordered_map<const aiTexture*, CoreEngine::ITexture*> mEmbeddedTextures;
	};
}
