#pragma once
#include <Editor/Assets/TextureOrigin.hpp>
#include <Scene/Node.hpp>
#include <Systems/Renderer/Resource/ITexture.hpp>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace CoreEngine
{
    class BaseResourceManager;
}

namespace Editor
{
    // Asks which scene of a file with several scenes to open: their names and the one the file wants shown. Returns an index
    // in names, or nullopt when the user changed their mind.
    using SceneChooser =
        std::function<std::optional<size_t>(const std::vector<std::string>& names, size_t defaultScene)>;

    struct ModelImportResult
    {
        CoreEngine::Node* Root = nullptr; // The model's root node under the parent, null when nothing was imported
        size_t NodeCount = 0;             // Nodes of the model, the root included
        size_t MeshCount = 0;
        size_t VertexCount = 0;   // Vertices of all the meshes
        size_t TriangleCount = 0; // Triangles of all the meshes (the importer triangulates)
        bool Cancelled = false;   // chooseScene returned nothing: Root is null, but the file isn't at fault
        bool Flattened = false;   // Too many nodes: merged into one node (see Model::ISceneImporter)
        // Time of the whole load: reading the file, building the node tree and loading the textures (not the first
        // draw), without the wait for chooseScene. Set when Root is not null.
        double LoadMilliseconds = 0.0;
        // The textures the materials use and where each came from (a file path, or the name of an image embedded in
        // the model), once per texture. Borrowed from the resource manager; the caller can tell the TextureLibrary.
        std::vector<std::pair<CoreEngine::ITexture*, std::string>> Textures;
        std::vector<TextureOrigin> TextureOrigins; // One per entry of Textures, in the same order
        // What the file has that isn't shown, or not as the file asks (already logged by the importer).
        std::vector<std::string> Warnings;
    };

    // Reads a model file (glTF, FBX, OBJ, ...) into a tree of Nodes (Domain's SceneImporterFactory and ModelNodeBuilder).
    class ModelImport
    {
    public:
        // Adds the model under parent as a node called name (the file name without extension when name is empty).
        // resources creates the textures of the materials (null: no textures). A model that would need more than
        // maxEntities entities is merged into one node. On failure the result's Root is null and parent is unchanged.
        // chooseScene is asked when the file has several scenes (null: the file's default scene).
        static ModelImportResult Load(
            const std::string& path,
            CoreEngine::Node& parent,
            const std::string& name,
            CoreEngine::BaseResourceManager* resources,
            size_t maxEntities,
            const SceneChooser& chooseScene = {}
        );

        // File name of a UTF-8 path without folder and extension, "Model" when there is none.
        static std::string GetModelName(const std::string& path);
    };
}
