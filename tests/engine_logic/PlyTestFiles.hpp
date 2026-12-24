#pragma once
// File PLY tạo trong bộ nhớ. Không dùng PlyWriter: test phải bắt được lỗi mà bộ ghi và bộ đọc cùng mắc.
#include <Model/Formats/Ply/PlyError.hpp>
#include <Model/Formats/Ply/PlyReader.hpp>

#include <algorithm>
#include <bit>
#include <cstring>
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
