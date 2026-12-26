#pragma once
// File PLY tạo trong bộ nhớ. Không dùng PlyWriter: test phải bắt được lỗi mà bộ ghi và bộ đọc cùng mắc.
#include <Model/Formats/Ply/PlyError.hpp>
#include <Model/Formats/Ply/PlyReader.hpp>
#include <Model/Formats/Ply/PlySceneImporter.hpp>

#include <algorithm>
#include <bit>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <span>
#include <string>

inline std::string Ply(const std::string& format, const std::string& elements, const std::string& data)
{
    return "ply\nformat " + format + " 1.0\n" + elements + "end_header\n" + data;
}

template <class T> void Append(std::string& bytes, T value, bool isBigEndian)
{
    char raw[sizeof(T)];
    std::memcpy(raw, &value, sizeof(T));
    if (isBigEndian != (std::endian::native == std::endian::big))
    {
        std::reverse(raw, raw + sizeof(T));
    }
    bytes.append(raw, sizeof(T));
}

inline Model::PlyDocument ReadPly(const std::string& bytes)
{
    return Model::PlyReader::Read(std::as_bytes(std::span(bytes.data(), bytes.size())));
}

inline bool IsPlyRefused(const std::string& bytes)
{
    try
    {
        ReadPly(bytes);
        return false;
    }
    catch (const Model::PlyError&)
    {
        return true;
    }
}

// Ghi bytes vào <thư mục tạm>/folder/model.ply (folder là UTF-8), kèm các file cạnh nó, rồi đọc bằng PlySceneImporter.
inline std::unique_ptr<Model::ImportedScene> ImportPly(
    const std::string& bytes,
    CoreEngine::BaseResourceManager* resources = nullptr,
    const std::string& folder = "ip_ply_import",
    const std::vector<std::string>& nextToIt = {}
)
{
    const std::filesystem::path root =
        std::filesystem::temp_directory_path() / std::filesystem::path(std::u8string(folder.begin(), folder.end()));
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    const std::filesystem::path file = root / "model.ply";
    std::ofstream(file, std::ios::binary) << bytes;
    for (const std::string& name : nextToIt)
    {
        std::ofstream(root / name, std::ios::binary) << "image";
    }
    const std::u8string name = file.u8string();
    auto scene = Model::PlySceneImporter(resources).ImportScene(std::string(name.begin(), name.end()).c_str(), 1000);
    std::filesystem::remove_all(root);
    return scene;
}

inline bool SameElements(const Model::PlyDocument& first, const Model::PlyDocument& second)
{
    return std::ranges::equal(first.Elements, second.Elements, [](const auto& a, const auto& b) {
        return a.Name == b.Name && a.Count == b.Count &&
            std::ranges::equal(a.Properties, b.Properties, [](const auto& x, const auto& y) {
                   return x.Name == y.Name && x.Type == y.Type && x.CountType == y.CountType && x.Values == y.Values &&
                       x.Offsets == y.Offsets;
               });
    });
}
