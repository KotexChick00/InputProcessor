#include <Editor/Scene/ModelImport.hpp>
#include <Model/Importers/SceneImporterFactory.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <chrono>
#include <filesystem>
#include <memory>

namespace Editor
{
    ModelImportResult ModelImport::Load(
        const std::string& path,
        CoreEngine::Node& parent,
        const std::string& name,
        CoreEngine::BaseResourceManager* resources,
        size_t maxEntities,
        const SceneChooser& chooseScene
    )
    {
        ModelImportResult result;
        const auto loadStart = std::chrono::steady_clock::now();
        std::chrono::steady_clock::duration waited{};
        Model::SceneChooser choose;
        if (chooseScene)
        {
            choose = [&](const std::vector<std::string>& names, size_t defaultScene) {
                const auto waitStart = std::chrono::steady_clock::now();
                const std::optional<size_t> chosen = chooseScene(names, defaultScene);
                waited = std::chrono::steady_clock::now() - waitStart;
                result.Cancelled = !chosen.has_value();
                return chosen;
            };
        }

        const std::unique_ptr<Model::ISceneImporter> importer =
            Model::SceneImporterFactory::Create(Model::SceneImporterFactory::GetSpec(path), resources, choose);
        const std::unique_ptr<Model::ImportedScene> scene = importer->ImportScene(path.c_str(), maxEntities);
        if (scene == nullptr)
        {
            return result;
        }

        CoreEngine::Node* root = Model::ModelNodeBuilder::Build(*scene, parent, name.empty() ? GetModelName(path) : name);
        if (root == nullptr)
        {
            return result;
        }

        result.Root = root;
        result.MeshCount = scene->CountMeshes();
        for (const Model::ImportedNode& node : scene->Nodes)
        {
            for (const Model::ImportedMesh& mesh : node.Meshes)
            {
                result.VertexCount += mesh.Data.GetVertexCount();
                result.TriangleCount += mesh.Data.GetIndexCount() / 3;
            }
        }
        result.Flattened = scene->Flattened;
        result.Warnings = scene->Warnings;
        for (const Model::ImportedTexture& texture : scene->Textures)
        {
            result.Textures.emplace_back(texture.Texture, texture.Source);
            result.TextureOrigins.push_back({texture.EmbeddedBytes, texture.Sampler});
        }
        root->Traverse([&result](const CoreEngine::Node&) { ++result.NodeCount; });
        result.LoadMilliseconds =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - loadStart - waited).count();
        return result;
    }

    std::string ModelImport::GetModelName(const std::string& path)
    {
        // UTF-8 in and out: the path(std::string) of Windows would use the ANSI code page.
        const std::filesystem::path file(std::u8string(path.begin(), path.end()));
        const std::u8string stem = file.stem().u8string();
        return stem.empty() ? std::string("Model") : std::string(stem.begin(), stem.end());
    }
}
