#pragma once
#include "../ActiveAssert.hpp"
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

// Resource managers that create no GL object: they record what an importer asks for.


class TestTexture : public CoreEngine::ITexture {
public:
    void Config(const CoreEngine::TextureConfiguration&) override {}
    void SetTexture(const std::string&, unsigned int, CoreEngine::IShader*) override { }
    CoreEngine::TextureID GetTextureId() const override { return 1; }
};

class TestResources : public CoreEngine::BaseResourceManager {
public:
    int externalCount = 0, embeddedCount = 0;
    TestTexture texture;
    CoreEngine::IVertexBuffer* GetVertexBuffer(unsigned int) override { return nullptr; }
    CoreEngine::IIndexBuffer* GetIndexBuffer(unsigned int) override { return nullptr; }
    CoreEngine::IShader* GetShader(unsigned int) override { return nullptr; }
    CoreEngine::ITexture* GetTexture(unsigned int) override { return nullptr; }
    CoreEngine::ICubeMap* GetCubeMap(unsigned int) override { return nullptr; }
    CoreEngine::IUniformBuffer* GetUniformBuffer(unsigned int) override { return nullptr; }
    CoreEngine::IVertexBuffer* CreateVertexBuffer() override { return nullptr; }
    CoreEngine::IIndexBuffer* CreateIndexBuffer() override { return nullptr; }
    CoreEngine::IShader* CreateShaderFromSources(const std::string&, const std::string&) override { return nullptr; }
    CoreEngine::IShader* CreateShaderFromFiles(const std::string&, const std::string&) override { return nullptr; }
    CoreEngine::ICubeMap* CreateCubeMap(const CoreEngine::CubemapTextureFiles&) override { return nullptr; }
    CoreEngine::ICubeMap* CreateCubeMapFromFile(const std::string&) override { return nullptr; }
    CoreEngine::ICubeMap* CreateCubeMapFromFaces(const CoreEngine::CubeMapFaceImages&) override { return nullptr; }
    CoreEngine::IUniformBuffer* CreateUniformBuffer() override { return nullptr; }
    CoreEngine::ICubeMap* CreateCubeMapFromHdrFaces(const CoreEngine::CubeMapHdrFaces&) override { return nullptr; }
    CoreEngine::ICubeMap* CreatePrefilteredCubeMap(CoreEngine::ICubeMap&) override { return nullptr; }
    CoreEngine::ITexture* CreateFloatTexture(unsigned int, unsigned int, const float*) override { return nullptr; }
    CoreEngine::ITexture* CreateTexture(
        const std::string& path,
        CoreEngine::TextureColorSpace = CoreEngine::TextureColorSpace::Linear,
        const CoreEngine::TextureConfiguration& = {}
    ) override
    {
        assert(std::filesystem::exists(path));
        assert(std::filesystem::path(path).filename() == "texture.png");
        ++externalCount;
        return &texture;
    }
    CoreEngine::ITexture* CreateTextureFromMemory(
        const unsigned char* data,
        unsigned int size,
        CoreEngine::TextureColorSpace = CoreEngine::TextureColorSpace::Linear,
        const CoreEngine::TextureConfiguration& = {}
    ) override
    {
        assert(size > 8 && data[0] == 0x89 && data[1] == 'P' && data[2] == 'N' && data[3] == 'G');
        ++embeddedCount;
        return &texture;
    }
};

// Texture nhớ cách lấy mẫu của nó.
class ConfiguredTexture : public CoreEngine::ITexture {
public:
    CoreEngine::TextureConfiguration Applied;
    CoreEngine::TextureColorSpace ColorSpace = CoreEngine::TextureColorSpace::Linear;
    void Config(const CoreEngine::TextureConfiguration& config) override { Applied = config; }
    void SetTexture(const std::string&, unsigned int, CoreEngine::IShader*) override { }
    CoreEngine::TextureID GetTextureId() const override { return 1; }
};

// Mỗi texture nhớ cách lấy mẫu và không gian màu được yêu cầu, để biết importer xin gì cho ảnh nào. Như resource manager
// thật: một texture cho mỗi (file, không gian màu, cách lấy mẫu), và một texture mới cho mỗi lần tạo từ bộ nhớ.
class ConfiguredResources : public TestResources {
public:
    std::vector<std::unique_ptr<ConfiguredTexture>> Created;
    CoreEngine::ITexture* CreateTexture(
        const std::string& path,
        CoreEngine::TextureColorSpace colorSpace = CoreEngine::TextureColorSpace::Linear,
        const CoreEngine::TextureConfiguration& sampler = {}
    ) override
    {
        TestResources::CreateTexture(path);
        return FromFile(path, colorSpace, sampler);
    }
    CoreEngine::ITexture* CreateTextureFromMemory(
        const unsigned char* data,
        unsigned int size,
        CoreEngine::TextureColorSpace colorSpace = CoreEngine::TextureColorSpace::Linear,
        const CoreEngine::TextureConfiguration& sampler = {}
    ) override
    {
        TestResources::CreateTextureFromMemory(data, size);
        return Add(colorSpace, sampler);
    }

protected:
    CoreEngine::ITexture* FromFile(
        const std::string& path,
        CoreEngine::TextureColorSpace colorSpace,
        const CoreEngine::TextureConfiguration& sampler
    )
    {
        auto [entry, isNew] = mFiles.try_emplace({path, colorSpace, sampler}, nullptr);
        if (isNew) entry->second = Add(colorSpace, sampler);
        return entry->second;
    }
    CoreEngine::ITexture* Add(CoreEngine::TextureColorSpace colorSpace, const CoreEngine::TextureConfiguration& sampler)
    {
        ConfiguredTexture* texture = Created.emplace_back(std::make_unique<ConfiguredTexture>()).get();
        texture->ColorSpace = colorSpace;
        texture->Applied = sampler;
        return texture;
    }

private:
    std::map<
        std::tuple<std::string, CoreEngine::TextureColorSpace, CoreEngine::TextureConfiguration>,
        CoreEngine::ITexture*>
        mFiles;
};

// Resource manager nhận ảnh bất kỳ.
class ExportResources : public ConfiguredResources {
public:
    CoreEngine::ITexture* CreateTexture(
        const std::string& path,
        CoreEngine::TextureColorSpace colorSpace = CoreEngine::TextureColorSpace::Linear,
        const CoreEngine::TextureConfiguration& sampler = {}
    ) override
    {
        return FromFile(path, colorSpace, sampler);
    }
    CoreEngine::ITexture* CreateTextureFromMemory(
        const unsigned char*,
        unsigned int,
        CoreEngine::TextureColorSpace colorSpace = CoreEngine::TextureColorSpace::Linear,
        const CoreEngine::TextureConfiguration& sampler = {}
    ) override
    {
        return Add(colorSpace, sampler);
    }
};
