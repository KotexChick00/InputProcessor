#pragma once
#include <Scene/Node.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <Editor/Assets/Model/ModelData.hpp>
#include <Editor/Assets/TextureLibrary.hpp>
#include <string>

namespace Editor
{
    // Turns a ModelData (whichever IModelImporter read it) into a Node subtree: one node per model node with its
    // TransformComponent, each mesh a MeshComponent + a Phong MeshMaterialComponent (textures through the
    // TextureLibrary). A node holding several meshes gets one child per mesh; a translucent material adds a
    // blending MeshConfigComponent.
    class ModelSceneBuilder
    {
    public:
        // configuration: the renderer's states, the base of the MeshConfigComponents it adds.
        ModelSceneBuilder(TextureLibrary& textures, const CoreEngine::RendererConfiguration& configuration);

        // A new child of parent named name holding the model (the model's root node becomes it). Returns it.
        CoreEngine::Node* Build(const ModelData& model, CoreEngine::Node& parent, const std::string& name);
        // MeshComponents added by the last Build.
        int GetMeshCount() const { return mMeshCount; }

    private:
        void BuildNode(const ModelData& model, const ModelNodeData& source, CoreEngine::Node& target);
        void AddMesh(const ModelData& model, const ModelMeshData& mesh, CoreEngine::Node& target);
        CoreEngine::ITexture* LoadTexture(const ModelTextureData& texture);

    private:
        TextureLibrary& mTextures;
        CoreEngine::RendererConfiguration mConfiguration;
        int mMeshCount = 0;
    };
}
