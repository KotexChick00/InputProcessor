#include <Editor/Scene/ModelExport.hpp>
#include <Logger/Logger.hpp>
#include <Model/Gltf/GltfSceneExporter.hpp>
#include <Model/Importers/SceneImporterFactory.hpp>
#include <Model/NodeTreeReader.hpp>

namespace Editor
{
    ModelExportResult ModelExport::Save(const std::string& path, const CoreEngine::Node& sceneRoot, const TextureLibrary& textures)
    {
        const Model::ImportedScene scene = Model::NodeTreeReader::Read(sceneRoot, [&textures](CoreEngine::ITexture* texture)
        {
            const TextureOrigin origin = textures.GetOrigin(texture);
            return Model::ImportedTexture{texture, textures.GetPath(texture), origin.EmbeddedBytes, origin.Sampler};
        });
        for (const std::string& warning : scene.Warnings)
        {
            IP_CLIENT_WARN("Exporting '{}': {}", path, warning);
        }

        ModelExportResult result;
        result.Succeeded = Model::GltfSceneExporter().ExportScene(scene, path.c_str());
        result.NodeCount = scene.Nodes.size();
        result.MeshCount = scene.CountMeshes();
        result.Warnings = scene.Warnings;
        return result;
    }

    std::string ModelExport::AddExtension(const std::string& path, const std::string& extension)
    {
        const bool isGltf = Model::SceneImporterFactory::GetSpec(path) == Model::SceneImporterSpec::Gltf;
        return isGltf ? path : path + extension;
    }
}
