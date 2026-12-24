#pragma once
// File STL tạo trong bộ nhớ. Không dùng StlWriter: test phải bắt được lỗi mà bộ ghi và bộ đọc cùng mắc.
#include <Model/Formats/Stl/StlError.hpp>
#include <Model/Formats/Stl/StlReader.hpp>

#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <vector>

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
