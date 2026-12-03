#pragma once
#include <Editor/Assets/Model/IModelImporter.hpp>

struct aiNode;
struct aiMesh;
struct aiMaterial;
struct aiScene;

namespace Editor
{
    // IModelImporter adapting Assimp (glTF, GLB, OBJ, FBX, DAE, ...): Assimp's scene is converted into a ModelData
    // (node hierarchy with decomposed transforms, triangulated meshes, Phong-like materials, texture files or
    // embedded compressed images). The Assimp headers stay in the .cpp.
    class AssimpModelImporter : public IModelImporter
    {
    public:
        std::optional<ModelData> Import(const std::string& path) override;
        const char* GetFileDialogWildcard() const override;

    private:
        static ModelNodeData ConvertNode(const aiNode& source);
        static ModelMeshData ConvertMesh(const aiMesh& source);
        static ModelMaterialData ConvertMaterial(const aiMaterial& source, const aiScene& scene, const std::string& path);
        // The first texture of that aiTextureType, empty when none.
        static ModelTextureData ConvertTexture(const aiMaterial& source, int type, const aiScene& scene, const std::string& path);
    };
}
