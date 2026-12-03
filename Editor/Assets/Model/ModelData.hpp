#pragma once
#include <Systems/Renderer/Components/MeshData.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>
#include <vector>

namespace Editor
{
    // A model read from a file, independent of the library that read it (an IModelImporter fills it, the
    // ModelSceneBuilder turns it into a Node tree).

    // Where a material texture comes from: an image file, or an encoded image (png, jpg, ...) held in memory (e.g.
    // embedded in a .glb), then Path is only its label. Empty when the material has no such texture.
    struct ModelTextureData
    {
        std::string Path;
        std::vector<unsigned char> EncodedImage;

        bool IsEmpty() const { return Path.empty() && EncodedImage.empty(); }
        bool IsEmbedded() const { return !EncodedImage.empty(); }
    };

    struct ModelMaterialData
    {
        CoreEngine::ColorRGBA Diffuse = CoreEngine::ColorRGBA(0.8f, 0.8f, 0.8f); // Its alpha is the opacity
        CoreEngine::ColorRGBA Specular = CoreEngine::ColorRGBA(0.3f, 0.3f, 0.3f);
        float Shininess = 32.0f;
        ModelTextureData DiffuseTexture;
        ModelTextureData SpecularTexture;
    };

    struct ModelMeshData
    {
        std::string Name;
        CoreEngine::MeshData Mesh;  // Triangles, with indices
        int MaterialIndex = -1;     // In ModelData::Materials, -1 when none
    };

    // A node of the file's hierarchy: its transform relative to its parent and the meshes it holds.
    struct ModelNodeData
    {
        std::string Name;
        glm::vec3 Position = glm::vec3(0.0f);
        glm::quat Rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        glm::vec3 Scale = glm::vec3(1.0f);
        std::vector<unsigned int> MeshIndices; // In ModelData::Meshes
        std::vector<ModelNodeData> Children;
    };

    struct ModelData
    {
        ModelNodeData Root;
        std::vector<ModelMeshData> Meshes;
        std::vector<ModelMaterialData> Materials;
    };
}
