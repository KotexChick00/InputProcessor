#include <Editor/Scene/ModelExport.hpp>
#include <Logger/Logger.hpp>
#include <Model/Gltf/GltfSceneExporter.hpp>
#include <Model/Importers/SceneImporterFactory.hpp>
#include <Model/NodeTreeReader.hpp>
#include <string_view>

namespace Editor
{
    ModelExportResult ModelExport::Save(
        const std::string& path, const CoreEngine::Node& node, const TextureLibrary& textures
    )
    {
        const Model::ImportedScene scene =
            Model::NodeTreeReader::Read(node, [&textures](CoreEngine::ITexture* texture) {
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

    std::string ModelExport::GetFileName(const std::string& nodeName)
    {
        std::string result;
        for (const char character : nodeName)
        {
            const bool isAllowed = static_cast<unsigned char>(character) >= 0x20 &&
                std::string_view("<>:\"/\\|?*").find(character) == std::string_view::npos;
            result += isAllowed ? character : '_';
        }
        while (!result.empty() && (result.back() == '.' || result.back() == ' '))
        {
            result.pop_back();
        }
        return result.empty() ? "node" : result;
    }
}
