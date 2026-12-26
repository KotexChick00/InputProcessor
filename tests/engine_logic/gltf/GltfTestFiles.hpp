#pragma once
#include "../../ActiveAssert.hpp"
#include <Model/Formats/Gltf/GltfError.hpp>
#include <Model/Formats/Gltf/GltfReader.hpp>
#include <Model/Formats/Gltf/GltfSceneImporter.hpp>
#include <cstdint>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// glTF files made in memory.


inline std::span<const unsigned char> AsBytes(std::string_view text) {
    return { reinterpret_cast<const unsigned char*>(text.data()), text.size() };
}

// Một file glTF nhỏ: phần asset đúng, cộng các khoá truyền vào.
inline std::string GltfJson(const std::string& members) {
    return R"({"asset":{"version":"2.0"})" + (members.empty() ? "" : "," + members) + "}";
}

// File .glb gồm phần đầu và các chunk { loại, nội dung }.
inline std::string GlbBytes(const std::vector<std::pair<uint32_t, std::string>>& chunks, uint32_t version = 2, uint32_t extraLength = 0) {
    const auto word = [](uint32_t value) {
        return std::string{ static_cast<char>(value), static_cast<char>(value >> 8), static_cast<char>(value >> 16), static_cast<char>(value >> 24) };
    };
    std::string body;
    for (const auto& [type, data] : chunks) body += word(static_cast<uint32_t>(data.size())) + word(type) + data;
    return "glTF" + word(version) + word(static_cast<uint32_t>(12 + body.size()) + extraLength) + body;
}
constexpr uint32_t GlbJsonChunk = 0x4E4F534A, GlbBinChunk = 0x004E4942;

// Dựng một file .glb trong bộ nhớ: Add() thêm một accessor (kèm bufferView và dữ liệu), Write() ghép với phần JSON còn lại.
class GlbBuilder {
public:
    template <typename T>
    int Add(const std::vector<T>& values, Model::GltfComponentType componentType, const std::string& type, bool normalized = false) {
        static const std::map<std::string, size_t> ComponentCounts{
            {"SCALAR", 1}, {"VEC2", 2}, {"VEC3", 3}, {"VEC4", 4}, {"MAT4", 16}};
        const size_t size = values.size() * sizeof(T);
        mViews += (mCount ? "," : "") + std::format(R"({{"buffer":0,"byteOffset":{},"byteLength":{}}})", mData.size(), size);
        mAccessors += (mCount ? "," : "") + std::format(R"({{"bufferView":{},"componentType":{},"count":{},"type":"{}","normalized":{}}})", mCount,
            static_cast<int>(componentType), values.size() / ComponentCounts.at(type), type, normalized);
        mData.append(reinterpret_cast<const char*>(values.data()), size);
        mData.resize((mData.size() + 3) / 4 * 4);
        return mCount++;
    }
    int AddFloats(const std::vector<float>& values, const std::string& type) { return Add(values, Model::GltfComponentType::Float, type); }
    int AddIndices(const std::vector<uint16_t>& values) { return Add(values, Model::GltfComponentType::UnsignedShort, "SCALAR"); }

    // members: các khoá còn lại của file (nodes, meshes...).
    std::string Write(const std::string& members) const {
        return GlbBytes({ { GlbJsonChunk, GltfJson(std::format(R"("buffers":[{{"byteLength":{}}}],"bufferViews":[{}],"accessors":[{}],)", mData.size(), mViews, mAccessors) + members) },
            { GlbBinChunk, mData } });
    }

private:
    std::string mData, mViews, mAccessors;
    int mCount = 0;
};

// Đọc các byte của một file glTF thành cảnh. nullptr khi file bị từ chối; ngoại lệ khác Model::GltfError là lỗi của importer.
inline std::unique_ptr<Model::ImportedScene> ImportGltf(const std::string& bytes, CoreEngine::BaseResourceManager* resources = nullptr, const std::filesystem::path& directory = {}, size_t maxEntities = 1000) {
    try {
        return Model::GltfSceneImporter(resources).ImportDocument(Model::GltfReader::Read(AsBytes(bytes), directory), directory, maxEntities);
    } catch (const Model::GltfError&) {
        return nullptr;
    }
}
