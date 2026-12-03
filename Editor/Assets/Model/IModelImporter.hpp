#pragma once
#include <Editor/Assets/Model/ModelData.hpp>
#include <optional>
#include <string>

namespace Editor
{
    // Reads a model file into a ModelData. Each implementation adapts one model library (AssimpModelImporter), so
    // the rest of the editor never sees the library's types.
    class IModelImporter
    {
    public:
        virtual ~IModelImporter() = default;

        // The model of the file (UTF-8 path), nullopt (logged) when it can't be read.
        virtual std::optional<ModelData> Import(const std::string& path) = 0;
        // wxFileDialog wildcard of the files it reads.
        virtual const char* GetFileDialogWildcard() const = 0;
    };
}
