#include <Editor/Scene/ModelExport.hpp>
#include <Logger/Logger.hpp>
#include <Model/Formats/MeshFlattener.hpp>
#include <Model/Exporters/SceneExporterFactory.hpp>
#include <Model/NodeTreeReader.hpp>
#include <Model/Utf8Path.hpp>
#include <algorithm>
#include <filesystem>
#include <iterator>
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

    ModelExport::Target ModelExport::Resolve(const std::string& path, int filter)
    {
        struct FileType
        {
            const char* Extension;
            Model::MeshExportOptions Mesh;
        };
        // The "m, Y up" types keep the unit and axes of the scene; the other STL and PLY ones are for printing.
        constexpr Model::MeshExportOptions ForPrinting{};
        constexpr Model::MeshExportOptions AsInScene{Model::LengthUnit::Meter, Model::UpAxis::Y};
        static constexpr FileType Types[] = {
            {".glb", ForPrinting},
            {".gltf", ForPrinting},
            {".stl", ForPrinting},
            {".stl", AsInScene},
            {".ply", AsInScene},
            {".ply", ForPrinting},
            {".obj", AsInScene},
        };
        const FileType& chosen = Types[std::clamp(filter, 0, static_cast<int>(std::size(Types)) - 1)];
        Target target{AddExtension(path, chosen.Extension), chosen.Mesh};

        const auto spec = Model::SceneExporterFactory::GetSpec(target.File);
        const auto isOfFile = [&spec](const FileType& type) {
            return Model::SceneExporterFactory::GetSpec(std::string("file") + type.Extension) == spec;
        };
        if (!isOfFile(chosen))
        {
            const auto* const first = std::ranges::find_if(Types, isOfFile);
            if (first != std::end(Types))
            {
                target.Mesh = first->Mesh;
            }
        }
        return target;
    }

    std::vector<std::string> ModelExport::FindReplaced(const std::string& path)
    {
        const auto spec = Model::SceneExporterFactory::GetSpec(path).value_or(Model::SceneExporterSpec::Gltf);
        const std::filesystem::path file = Model::PathFromUtf8(path);
        const std::string stem = Model::PathToUtf8(file.stem());
        std::error_code error;
        const bool isNew = !std::filesystem::exists(file, error);

        std::vector<std::string> replaced;
        for (const std::string& name : Model::SceneExporterFactory::Create(spec)->GetCompanionNames(path.c_str()))
        {
            const std::filesystem::path companion = Model::PathFromUtf8(name);
            // "car.mtl" and "car_textures" are car.obj's own; "_a.mtl" of "#a.obj" may be another model's.
            const bool isOwnName = Model::PathToUtf8(companion.stem()) == stem || name == stem + "_textures";
            if ((isNew || !isOwnName) && std::filesystem::exists(file.parent_path() / companion, error))
            {
                replaced.push_back(name);
            }
        }
        return replaced;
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
