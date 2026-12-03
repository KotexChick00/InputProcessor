#include <Editor/Assets/Model/ModelSceneBuilder.hpp>
#include <Logger/Logger.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>
#include <Systems/Renderer/Components/MeshConfigComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>
#include <Systems/Renderer/Material/PhongMaterialData.hpp>
#include <Systems/Transform/TransformComponent.hpp>
#include <format>

namespace Editor
{
    using CoreEngine::Node;

    ModelSceneBuilder::ModelSceneBuilder(TextureLibrary& textures, const CoreEngine::RendererConfiguration& configuration)
        : mTextures(textures)
        , mConfiguration(configuration)
    {
    }

    Node* ModelSceneBuilder::Build(const ModelData& model, Node& parent, const std::string& name)
    {
        mMeshCount = 0;
        Node* root = parent.CreateChild(name);
        BuildNode(model, model.Root, *root);
        return root;
    }

    void ModelSceneBuilder::BuildNode(const ModelData& model, const ModelNodeData& source, Node& target)
    {
        target.AddComponent<CoreEngine::TransformComponent>(source.Position, source.Rotation, source.Scale);

        if (source.MeshIndices.size() == 1)
        {
            AddMesh(model, model.Meshes[source.MeshIndices[0]], target);
        }
        else
        {
            for (size_t i = 0; i < source.MeshIndices.size(); ++i)
            {
                const ModelMeshData& mesh = model.Meshes[source.MeshIndices[i]];
                Node* child = target.CreateChild(!mesh.Name.empty() ? mesh.Name : std::format("Mesh {}", i));
                child->AddComponent<CoreEngine::TransformComponent>();
                AddMesh(model, mesh, *child);
            }
        }

        for (const ModelNodeData& child : source.Children)
        {
            BuildNode(model, child, *target.CreateChild(!child.Name.empty() ? child.Name : "Node"));
        }
    }

    void ModelSceneBuilder::AddMesh(const ModelData& model, const ModelMeshData& mesh, Node& target)
    {
        if (!mesh.Mesh.IsValid() || mesh.Mesh.Indices.empty())
        {
            IP_CLIENT_WARN("Skipped the mesh '{}': no triangles", mesh.Name);
            return;
        }
        target.AddComponent<CoreEngine::MeshComponent>(mesh.Mesh);
        ++mMeshCount;

        CoreEngine::PhongMaterialData& material = target.AddComponent<CoreEngine::MeshMaterialComponent>()->EmplaceMaterialData<CoreEngine::PhongMaterialData>();
        material.UseVertexColor = !mesh.Mesh.Colors.empty();
        if (mesh.MaterialIndex < 0 || mesh.MaterialIndex >= static_cast<int>(model.Materials.size()))
        {
            material.Diffuse = ModelMaterialData().Diffuse;
            return;
        }

        const ModelMaterialData& source = model.Materials[mesh.MaterialIndex];
        material.Diffuse = source.Diffuse;
        material.Specular = source.Specular;
        material.Shininess = source.Shininess;
        material.DiffuseTexture = LoadTexture(source.DiffuseTexture);
        material.SpecularTexture = LoadTexture(source.SpecularTexture);
        if (source.Diffuse.Alpha >= 1.0f)
        {
            return;
        }

        // Translucent: standard alpha blending, like the Transparent field of the MeshConfigInspector.
        CoreEngine::MeshConfigComponent* config = target.AddComponent<CoreEngine::MeshConfigComponent>(mConfiguration);
        config->BlendOptions.Enabled = true;
        config->BlendOptions.SourceFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::SourceAlpha;
        config->BlendOptions.DestinationFactorRGBFunc = CoreEngine::BlendRGBFactorFunc::OneMinusSourceAlpha;
        config->BlendOptions.SourceAlphaFactorFunc = CoreEngine::BlendAlphaFactorFunc::One;
        config->BlendOptions.DestinationAlphaFactorFunc = CoreEngine::BlendAlphaFactorFunc::OneMinusSourceAlpha;
    }

    CoreEngine::ITexture* ModelSceneBuilder::LoadTexture(const ModelTextureData& texture)
    {
        if (texture.IsEmpty())
        {
            return nullptr;
        }
        if (texture.IsEmbedded())
        {
            return mTextures.LoadFromMemory(texture.Path, texture.EncodedImage.data(), static_cast<unsigned int>(texture.EncodedImage.size()));
        }
        return mTextures.Load(texture.Path);
    }
}
