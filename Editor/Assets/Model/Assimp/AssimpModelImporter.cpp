#include <Editor/Assets/Model/Assimp/AssimpModelImporter.hpp>
#include <Logger/Logger.hpp>

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <algorithm>
#include <filesystem>
#include <format>

namespace Editor
{
    using CoreEngine::ColorRGBA;

    namespace
    {
        std::filesystem::path ToPath(const std::string& utf8)
        {
            return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
        }

        std::string ToUtf8(const std::filesystem::path& path)
        {
            const std::u8string text = path.u8string();
            return std::string(text.begin(), text.end());
        }

        ColorRGBA ToColor(const aiColor4D& color)
        {
            return ColorRGBA(color.r, color.g, color.b, color.a);
        }
    }

    const char* AssimpModelImporter::GetFileDialogWildcard() const
    {
        return "3D models (*.gltf;*.glb;*.obj;*.fbx;*.dae;*.3ds;*.blend;*.ply;*.stl)|*.gltf;*.glb;*.obj;*.fbx;*.dae;*.3ds;*.blend;*.ply;*.stl|"
               "All files (*.*)|*.*";
    }

    std::optional<ModelData> AssimpModelImporter::Import(const std::string& path)
    {
        Assimp::Importer importer;
        // Points and lines are dropped: the meshes are drawn as triangles.
        importer.SetPropertyInteger(AI_CONFIG_PP_SBP_REMOVE, aiPrimitiveType_POINT | aiPrimitiveType_LINE);
        const aiScene* scene = importer.ReadFile(path, aiProcess_Triangulate | aiProcess_FlipUVs | aiProcess_GenSmoothNormals | aiProcess_JoinIdenticalVertices | aiProcess_SortByPType);
        if (scene == nullptr || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE) != 0 || scene->mRootNode == nullptr)
        {
            IP_CLIENT_ERROR("Couldn't import the model '{}': {}", path, importer.GetErrorString());
            return std::nullopt;
        }

        ModelData model;
        model.Materials.reserve(scene->mNumMaterials);
        for (unsigned int i = 0; i < scene->mNumMaterials; ++i)
        {
            model.Materials.push_back(ConvertMaterial(*scene->mMaterials[i], *scene, path));
        }
        model.Meshes.reserve(scene->mNumMeshes);
        for (unsigned int i = 0; i < scene->mNumMeshes; ++i)
        {
            model.Meshes.push_back(ConvertMesh(*scene->mMeshes[i]));
        }
        model.Root = ConvertNode(*scene->mRootNode);
        IP_CLIENT_DEBUG("Read the model '{}' ({} meshes, {} materials)", path, model.Meshes.size(), model.Materials.size());
        return model;
    }

    ModelNodeData AssimpModelImporter::ConvertNode(const aiNode& source)
    {
        ModelNodeData node;
        node.Name = source.mName.C_Str();

        aiVector3D scale;
        aiQuaternion rotation;
        aiVector3D position;
        source.mTransformation.Decompose(scale, rotation, position);
        node.Position = glm::vec3(position.x, position.y, position.z);
        node.Rotation = glm::quat(rotation.w, rotation.x, rotation.y, rotation.z);
        node.Scale = glm::vec3(scale.x, scale.y, scale.z);

        node.MeshIndices.assign(source.mMeshes, source.mMeshes + source.mNumMeshes);
        node.Children.reserve(source.mNumChildren);
        for (unsigned int i = 0; i < source.mNumChildren; ++i)
        {
            node.Children.push_back(ConvertNode(*source.mChildren[i]));
        }
        return node;
    }

    ModelMeshData AssimpModelImporter::ConvertMesh(const aiMesh& source)
    {
        ModelMeshData result;
        result.Name = source.mName.C_Str();
        result.MaterialIndex = static_cast<int>(source.mMaterialIndex);

        CoreEngine::MeshData& data = result.Mesh;
        const unsigned int vertexCount = source.mNumVertices;
        data.Positions.reserve(vertexCount);
        for (unsigned int i = 0; i < vertexCount; ++i)
        {
            data.Positions.emplace_back(source.mVertices[i].x, source.mVertices[i].y, source.mVertices[i].z);
        }
        if (source.HasNormals())
        {
            data.Normals.reserve(vertexCount);
            for (unsigned int i = 0; i < vertexCount; ++i)
            {
                data.Normals.emplace_back(source.mNormals[i].x, source.mNormals[i].y, source.mNormals[i].z);
            }
        }
        if (source.HasTextureCoords(0))
        {
            data.TextureCoordinates.reserve(vertexCount);
            for (unsigned int i = 0; i < vertexCount; ++i)
            {
                data.TextureCoordinates.emplace_back(source.mTextureCoords[0][i].x, source.mTextureCoords[0][i].y);
            }
        }
        if (source.HasVertexColors(0))
        {
            data.Colors.reserve(vertexCount);
            for (unsigned int i = 0; i < vertexCount; ++i)
            {
                data.Colors.push_back(ToColor(source.mColors[0][i]));
            }
        }

        data.Indices.reserve(static_cast<size_t>(source.mNumFaces) * 3);
        for (unsigned int i = 0; i < source.mNumFaces; ++i)
        {
            const aiFace& face = source.mFaces[i];
            if (face.mNumIndices == 3)
            {
                data.Indices.insert(data.Indices.end(), face.mIndices, face.mIndices + 3);
            }
        }
        return result;
    }

    ModelMaterialData AssimpModelImporter::ConvertMaterial(const aiMaterial& source, const aiScene& scene, const std::string& path)
    {
        ModelMaterialData material;

        aiColor4D diffuse(0.8f, 0.8f, 0.8f, 1.0f);
        if (source.Get(AI_MATKEY_BASE_COLOR, diffuse) != AI_SUCCESS)
        {
            source.Get(AI_MATKEY_COLOR_DIFFUSE, diffuse);
        }
        float opacity = 1.0f;
        if (source.Get(AI_MATKEY_OPACITY, opacity) == AI_SUCCESS)
        {
            diffuse.a = std::min(diffuse.a, opacity);
        }
        material.Diffuse = ToColor(diffuse);

        aiColor4D specular(0.3f, 0.3f, 0.3f, 1.0f);
        source.Get(AI_MATKEY_COLOR_SPECULAR, specular);
        material.Specular = ToColor(specular);

        float shininess = 0.0f;
        if (source.Get(AI_MATKEY_SHININESS, shininess) == AI_SUCCESS && shininess >= 1.0f)
        {
            material.Shininess = std::min(shininess, 1024.0f);
        }

        material.DiffuseTexture = ConvertTexture(source, aiTextureType_DIFFUSE, scene, path);
        if (material.DiffuseTexture.IsEmpty())
        {
            material.DiffuseTexture = ConvertTexture(source, aiTextureType_BASE_COLOR, scene, path);
        }
        material.SpecularTexture = ConvertTexture(source, aiTextureType_SPECULAR, scene, path);
        return material;
    }

    ModelTextureData AssimpModelImporter::ConvertTexture(const aiMaterial& source, int type, const aiScene& scene, const std::string& path)
    {
        ModelTextureData texture;
        const aiTextureType textureType = static_cast<aiTextureType>(type);
        aiString file;
        if (source.GetTextureCount(textureType) == 0 || source.GetTexture(textureType, 0, &file) != AI_SUCCESS)
        {
            return texture;
        }

        if (const aiTexture* embedded = scene.GetEmbeddedTexture(file.C_Str()))
        {
            if (embedded->mHeight != 0)
            {
                IP_CLIENT_WARN("Skipped the uncompressed embedded texture '{}' of '{}'", file.C_Str(), path);
                return texture;
            }
            // Compressed (png, jpg, ...): mWidth is its size in bytes.
            const unsigned char* bytes = reinterpret_cast<const unsigned char*>(embedded->pcData);
            texture.EncodedImage.assign(bytes, bytes + embedded->mWidth);
            texture.Path = std::format("{}#{}", path, file.C_Str());
            return texture;
        }

        // Relative to the model's folder (an absolute path stays as is).
        texture.Path = ToUtf8(ToPath(path).parent_path() / ToPath(file.C_Str()));
        return texture;
    }
}
