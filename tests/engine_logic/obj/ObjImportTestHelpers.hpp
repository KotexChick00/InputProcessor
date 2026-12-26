#pragma once
#include "../TestHelpers.hpp"
#include "../TestResources.hpp"
#include <Model/Fallback/Assimp/AssimpSceneImporter.hpp>
#include <Model/Formats/Obj/MtlReader.hpp>
#include <Model/Formats/Obj/ObjError.hpp>
#include <Model/Formats/Obj/ObjReader.hpp>
#include <Model/Formats/Obj/ObjSceneImporter.hpp>
#include <stb_image.h>
#include <stb_image_write.h>
#include <array>
#include <iostream>
#include <map>
#include <span>

namespace ObjImportTestHelpers
{
    inline Model::ObjDocument Read(const std::string& bytes)
    {
        return Model::ObjReader::Read(std::as_bytes(std::span(bytes.data(), bytes.size())));
    }

    inline bool IsRefused(const std::string& bytes)
    {
        try
        {
            Read(bytes);
            return false;
        }
        catch (const Model::ObjError&)
        {
            return true;
        }
    }

    // Ghi model.obj (và các file đi kèm) vào thư mục tạm rồi đọc.
    inline std::unique_ptr<Model::ImportedScene> ImportObj(
        const std::string& obj,
        std::vector<std::pair<std::string, std::string>> extraFiles = {},
        CoreEngine::BaseResourceManager* resources = nullptr,
        size_t maxEntities = 1000
    )
    {
        extraFiles.emplace_back("model.obj", obj);
        const auto root = WriteModelFiles("InputProcessorObjImport", extraFiles);
        return Model::ObjSceneImporter(resources).ImportScene(ToUtf8(root / "model.obj").c_str(), maxEntities);
    }

    // Như resource manager thật: nullptr khi file không phải ảnh đọc được. Đếm số lần được xin texture từ file.
    class ImageResources : public ConfiguredResources
    {
    public:
        int FileRequests = 0;
        CoreEngine::ITexture* CreateTexture(
            const std::string& path,
            CoreEngine::TextureColorSpace colorSpace = CoreEngine::TextureColorSpace::Linear,
            const CoreEngine::TextureConfiguration& sampler = {}
        ) override
        {
            ++FileRequests;
            std::ifstream stream(std::filesystem::path(std::u8string(path.begin(), path.end())), std::ios::binary);
            const std::string bytes{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
            int width = 0, height = 0, channels = 0;
            const auto* data = reinterpret_cast<const unsigned char*>(bytes.data());
            if (!stbi_info_from_memory(data, static_cast<int>(bytes.size()), &width, &height, &channels))
            {
                return nullptr;
            }
            return FromFile(path, colorSpace, sampler);
        }
    };
}
