#include <Editor/Scene/ModelExport.hpp>
#include <Logger/Logger.hpp>
#include <Model/Formats/MeshFlattener.hpp>
#include <Model/Exporters/SceneExporterFactory.hpp>
#include <Model/NodeTreeReader.hpp>
#include <string_view>

namespace Editor
{
    ModelExportResult ModelExport::Save(
        const std::string& path,
        const CoreEngine::Node& node,
        const TextureLibrary& textures,
        const Model::MeshExportOptions& mesh
    )
    {
        // A path without a known extension makes a .gltf
        const auto spec = Model::SceneExporterFactory::GetSpec(path).value_or(Model::SceneExporterSpec::Gltf);
        const auto exporter = Model::SceneExporterFactory::Create(spec, mesh);
        const auto findTexture = [&textures](CoreEngine::ITexture* texture) {
            const TextureOrigin origin = textures.GetOrigin(texture);
            return Model::ImportedTexture{texture, origin.Source, origin.EmbeddedBytes, origin.Sampler};
        };
        const Model::ImportedScene scene = Model::NodeTreeReader::Read(
            node, findTexture, exporter->HoldsScene() ? Model::SkinExport::Joints : Model::SkinExport::Pose
        );

        ModelExportResult result;
        result.HoldsScene = exporter->HoldsScene();
        result.Warnings = scene.Warnings;
        for (const std::string& warning : exporter->FindDropped(scene))
        {
            result.Warnings.push_back(warning);
        }
        for (const std::string& warning : result.Warnings)
        {
            IP_CLIENT_WARN("Exporting '{}': {}", path, warning);
        }
        result.Succeeded = exporter->ExportScene(scene, path.c_str());
        result.NodeCount = scene.Nodes.size();
        // A format that keeps only the shape writes no hidden mesh.
        result.MeshCount = result.HoldsScene ? scene.CountMeshes() : Model::CountShownMeshes(scene);
        return result;
    }

    std::string ModelExport::AddExtension(const std::string& path, const std::string& extension)
    {
        return Model::SceneExporterFactory::GetSpec(path) ? path : path + extension;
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
