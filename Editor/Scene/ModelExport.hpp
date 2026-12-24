#pragma once
#include <Editor/Assets/TextureLibrary.hpp>
#include <Model/Formats/Stl/StlSceneExporter.hpp>
#include <Scene/Node.hpp>
#include <string>
#include <vector>

namespace Editor
{
    struct ModelExportResult
    {
        bool Succeeded = false; // False (logged) when the file can't be written; an older file is left as it was
        size_t NodeCount = 0;   // Nodes and meshes in the file
        size_t MeshCount = 0;
        bool HoldsScene =
            true; // False for a format that keeps only the shape (STL): the file doesn't stand for the scene
        std::vector<std::string> Warnings; // What the scene has that the file can't hold (already logged)
    };

    // Writes a scene to a glTF or STL file (Domain's NodeTreeReader and SceneExporterFactory).
    class ModelExport
    {
    public:
        // path is UTF-8: .stl makes a binary STL file as stl says, .glb one glTF file; any other extension a .gltf with a
        // .bin and a texture folder next to it.
        // node is the scene root for the whole scene; any other node is written alone with its subtree, where it stands in
        // the scene. textures knows where the textures of the materials came from.
        static ModelExportResult Save(
            const std::string& path,
            const CoreEngine::Node& node,
            const TextureLibrary& textures,
            const Model::StlExportOptions& stl = {}
        );

        // path, with extension added unless it already ends with .gltf, .glb or .stl.
        static std::string AddExtension(const std::string& path, const std::string& extension);

        // The name of a node made into a file name without extension: a character Windows doesn't allow becomes '_'.
        static std::string GetFileName(const std::string& nodeName);
    };
}
