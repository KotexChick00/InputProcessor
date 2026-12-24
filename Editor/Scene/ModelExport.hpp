#pragma once
#include <Editor/Assets/TextureLibrary.hpp>
#include <Model/Formats/MeshExportOptions.hpp>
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
            true; // False for a format that keeps only the shape (STL, PLY): the file doesn't stand for the scene
        std::vector<std::string> Warnings; // What the scene has that the file can't hold (already logged)
    };

    // Writes a scene to a glTF, STL, PLY or OBJ file (Domain's NodeTreeReader and SceneExporterFactory).
    class ModelExport
    {
    public:
        // What the export dialog asks for: the file to write (UTF-8) and, for .stl and .ply, its unit and up axis.
        struct Target
        {
            std::string File;
            Model::MeshExportOptions Mesh;
        };

        // path as the user chose it, filter the index of the file type chosen in the dialog (the order of its filters: glb,
        // gltf, STL mm Z up, STL m Y up, PLY m Y up, PLY mm Z up, OBJ m Y up; an index past the end is the last one).
        // An extension typed under another file type takes the unit and axes of the first type with that extension.
        static Target Resolve(const std::string& path, int filter);

        // path is UTF-8: .stl and .ply make a binary file in the unit and up axis of mesh, .obj an OBJ file with its .mtl
        // and texture folder next to it, .glb one glTF file; any other extension a .gltf with a .bin and a texture folder
        // next to it.
        // node is the scene root for the whole scene; any other node is written alone with its subtree, where it stands in
        // the scene. textures knows where the textures of the materials came from.
        static ModelExportResult Save(
            const std::string& path,
            const CoreEngine::Node& node,
            const TextureLibrary& textures,
            const Model::MeshExportOptions& mesh = {}
        );

        // The names of the files and folders that an export to path would replace although the file dialog asked about
        // path only (the exporter's companions, e.g. the .mtl of an .obj): those that exist, when path is a new file or
        // their name doesn't come from its name. Re-exporting over a file's own companions gives nothing.
        static std::vector<std::string> FindReplaced(const std::string& path);

        // path, with extension added unless it already ends with .gltf, .glb, .stl, .ply or .obj.
        static std::string AddExtension(const std::string& path, const std::string& extension);

        // The name of a node made into a file name without extension: a character Windows doesn't allow becomes '_'.
        static std::string GetFileName(const std::string& nodeName);
    };
}
