#pragma once
// File STL tạo trong bộ nhớ. Không dùng StlWriter: test phải bắt được lỗi mà bộ ghi và bộ đọc cùng mắc.
#include <Model/Formats/Stl/StlError.hpp>
#include <Model/Formats/Stl/StlReader.hpp>
#include <Model/Formats/Stl/StlSceneImporter.hpp>

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <span>
#include <string>
#include <vector>

// Ghi bytes vào <thư mục tạm>/folder/model.stl (folder là UTF-8) rồi đọc bằng StlSceneImporter.
inline std::unique_ptr<Model::ImportedScene> ImportStl(
    const std::string& bytes, const std::string& folder = "ip_stl_import", size_t maxEntities = 1000
)
{
    const std::filesystem::path root =
        std::filesystem::temp_directory_path() / std::filesystem::path(std::u8string(folder.begin(), folder.end()));
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    const std::filesystem::path file = root / "model.stl";
    std::ofstream(file, std::ios::binary) << bytes;
    const std::u8string name = file.u8string();
    auto scene = Model::StlSceneImporter().ImportScene(std::string(name.begin(), name.end()).c_str(), maxEntities);
    std::filesystem::remove_all(root);
    return scene;
}

inline std::span<const std::byte> StlBytes(const std::string& bytes)
{
    return std::as_bytes(std::span(bytes.data(), bytes.size()));
}

inline std::string BinaryStl(const std::vector<Model::StlTriangle>& triangles, std::string header = "test")
{
    std::string bytes = std::move(header);
    bytes.resize(80, '\0');
    const auto append = [&bytes](const void* value, size_t size) {
        bytes.append(static_cast<const char*>(value), size);
    };
    const auto count = static_cast<std::uint32_t>(triangles.size());
    append(&count, sizeof(count));
    for (const Model::StlTriangle& triangle : triangles)
    {
        append(&triangle.Normal, 3 * sizeof(float));
        for (const glm::vec3& vertex : triangle.Vertices)
        {
            append(&vertex, 3 * sizeof(float));
        }
        append(&triangle.Attribute, sizeof(triangle.Attribute));
    }
    return bytes;
}

inline bool IsRefused(const std::string& bytes)
{
    try
    {
        Model::StlReader::Read(StlBytes(bytes));
        return false;
    }
    catch (const Model::StlError&)
    {
        return true;
    }
}
