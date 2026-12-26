#pragma once
#include "../../ActiveAssert.hpp"
#include "../TestHelpers.hpp"
#include "../TestResources.hpp"
#include <Model/Formats/Gltf/GltfSceneExporter.hpp>
#include <Model/Fallback/Assimp/AssimpMaterialReader.hpp>
#include <Model/Fallback/Assimp/AssimpSceneImporter.hpp>
#include <Model/Formats/MetallicRoughnessPacker.hpp>
#include <Model/ModelNodeBuilder.hpp>
#include <Model/NodeTreeReader.hpp>
#include <assimp/scene.h>
#include <stb_image.h>
#include <stb_image_write.h>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace AssimpPbrTestHelpers
{
    using Bytes = std::vector<unsigned char>;

    // PNG xám width x height, mọi pixel bằng value.
    inline Bytes GrayPng(int width, int height, unsigned char value)
    {
        const Bytes pixels(static_cast<size_t>(width) * height, value);
        Bytes png;
        const auto append = [](void* target, void* data, int count) {
            const auto* begin = static_cast<const unsigned char*>(data);
            static_cast<Bytes*>(target)->insert(static_cast<Bytes*>(target)->end(), begin, begin + count);
        };
        const int isWritten = stbi_write_png_to_func(append, &png, width, height, 1, pixels.data(), width);
        assert(isWritten);
        return png;
    }

    inline Bytes GrayPng(int size, unsigned char value)
    {
        return GrayPng(size, size, value);
    }

    inline void WriteBytes(const std::filesystem::path& file, const Bytes& bytes)
    {
        std::ofstream stream(file, std::ios::binary);
        stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        assert(stream);
    }

    // Ảnh ghép phải rộng và cao size, mọi pixel bằng (255, roughness, metallic).
    inline void CheckPacked(const std::shared_ptr<const Bytes>& png, int size, int roughness, int metallic)
    {
        assert(png);
        int width = 0, height = 0, channels = 0;
        stbi_set_flip_vertically_on_load(false);
        const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
            stbi_load_from_memory(png->data(), static_cast<int>(png->size()), &width, &height, &channels, 0),
            &stbi_image_free
        );
        assert(pixels && width == size && height == size && channels == 3);
        for (int i = 0; i < size * size; ++i)
        {
            const stbi_uc* pixel = pixels.get() + static_cast<size_t>(i) * 3;
            assert(pixel[0] == 255 && pixel[1] == roughness && pixel[2] == metallic);
        }
    }

    inline const Model::ImportedPbr& PbrOf(const Model::ImportedMaterial& material)
    {
        const auto* pbr = std::get_if<Model::ImportedPbr>(&material.Shading);
        assert(pbr);
        return *pbr;
    }

    inline std::vector<Model::ImportedMaterial> MaterialsOf(const Model::ImportedScene& scene)
    {
        std::vector<Model::ImportedMaterial> materials;
        for (const Model::ImportedNode& node : scene.Nodes)
        {
            for (const Model::ImportedMesh& mesh : node.Meshes)
            {
                materials.push_back(mesh.Material);
            }
        }
        return materials;
    }

    inline const Model::ImportedTexture& RecordOf(const Model::ImportedScene& scene, const CoreEngine::ITexture* texture)
    {
        const auto record = std::ranges::find(scene.Textures, texture, &Model::ImportedTexture::Texture);
        assert(record != scene.Textures.end());
        return *record;
    }

    inline CoreEngine::TextureColorSpace ColorSpaceOf(const CoreEngine::ITexture* texture)
    {
        const auto* configured = dynamic_cast<const ConfiguredTexture*>(texture);
        assert(configured);
        return configured->ColorSpace;
    }
}
