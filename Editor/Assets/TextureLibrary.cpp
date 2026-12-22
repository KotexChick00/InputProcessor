#include <Editor/Assets/TextureLibrary.hpp>
#include <ECS/SystemManager.hpp>
#include <Logger/Logger.hpp>
#include <Systems/Renderer/RendererSystem.hpp>
#include <filesystem>

namespace Editor
{
    namespace
    {
        bool SameFaces(const CoreEngine::CubemapTextureFiles& first, const CoreEngine::CubemapTextureFiles& second)
        {
            return first.Right == second.Right && first.Left == second.Left && first.Top == second.Top && first.Bot == second.Bot && first.Front == second.Front && first.Back == second.Back;
        }
    }

    CoreEngine::ITexture* TextureLibrary::Load(const std::string& path, CoreEngine::TextureColorSpace colorSpace)
    {
        if (path.empty())
        {
            return nullptr;
        }
        if (!FileExists(path))
        {
            IP_CLIENT_WARN("Texture file '{}' doesn't exist", path);
            return nullptr;
        }

        CoreEngine::BaseResourceManager* resources = GetResourceManager();
        CoreEngine::ITexture* texture = resources != nullptr ? resources->CreateTexture(path, colorSpace) : nullptr;
        if (texture == nullptr)
        {
            IP_CLIENT_WARN("Texture '{}' couldn't be loaded", path);
            return nullptr;
        }
        mTextures[texture].Path = path;
        return texture;
    }

    CoreEngine::ITexture* TextureLibrary::LoadFromMemory(const std::string& label, const unsigned char* data, unsigned int size)
    {
        for (const auto& [texture, source] : mTextures)
        {
            if (source.Path == label)
            {
                return const_cast<CoreEngine::ITexture*>(texture);
            }
        }
        if (data == nullptr || size == 0)
        {
            return nullptr;
        }

        CoreEngine::BaseResourceManager* resources = GetResourceManager();
        CoreEngine::ITexture* texture = resources != nullptr ? resources->CreateTextureFromMemory(data, size) : nullptr;
        if (texture == nullptr)
        {
            IP_CLIENT_WARN("Texture '{}' couldn't be decoded", label);
            return nullptr;
        }
        TextureSource& source = mTextures[texture];
        source.Path = label;
        source.Origin.EmbeddedBytes = std::make_shared<const std::vector<unsigned char>>(data, data + size);
        return texture;
    }

    void TextureLibrary::Register(const CoreEngine::ITexture* texture, const std::string& source, const TextureOrigin& origin)
    {
        if (texture != nullptr && !source.empty())
        {
            mTextures.try_emplace(texture, TextureSource{source, origin});
        }
    }

    std::string TextureLibrary::GetPath(const CoreEngine::ITexture* texture) const
    {
        const auto it = mTextures.find(texture);
        return it != mTextures.end() ? it->second.Path : std::string();
    }

    TextureOrigin TextureLibrary::GetOrigin(const CoreEngine::ITexture* texture) const
    {
        const auto it = mTextures.find(texture);
        return it != mTextures.end() ? it->second.Origin : TextureOrigin();
    }

    CoreEngine::ICubeMap* TextureLibrary::LoadCubeMap(const std::string& image)
    {
        if (image.empty())
        {
            return nullptr;
        }
        CubeMapSource source;
        source.Image = image;
        if (CoreEngine::ICubeMap* loaded = FindCubeMap(source))
        {
            return loaded;
        }
        if (!FileExists(image))
        {
            IP_CLIENT_WARN("Cubemap image '{}' doesn't exist", image);
            return nullptr;
        }

        CoreEngine::BaseResourceManager* resources = GetResourceManager();
        CoreEngine::ICubeMap* cubeMap = resources != nullptr ? resources->CreateCubeMapFromFile(image) : nullptr;
        if (cubeMap == nullptr)
        {
            IP_CLIENT_WARN("Cubemap image '{}' couldn't be loaded (expected a 4:3 or 3:4 cross, or a 2:1 panorama)", image);
            return nullptr;
        }
        mCubeMaps[cubeMap] = source;
        return cubeMap;
    }

    CoreEngine::ICubeMap* TextureLibrary::LoadCubeMap(const CoreEngine::CubemapTextureFiles& faces)
    {
        CubeMapSource source;
        source.Faces = faces;
        if (CoreEngine::ICubeMap* loaded = FindCubeMap(source))
        {
            return loaded;
        }
        for (const std::string* face : {&faces.Right, &faces.Left, &faces.Top, &faces.Bot, &faces.Front, &faces.Back})
        {
            if (!FileExists(*face))
            {
                IP_CLIENT_WARN("Cubemap face '{}' doesn't exist", *face);
                return nullptr;
            }
        }

        CoreEngine::BaseResourceManager* resources = GetResourceManager();
        CoreEngine::ICubeMap* cubeMap = resources != nullptr ? resources->CreateCubeMap(faces) : nullptr;
        if (cubeMap == nullptr)
        {
            IP_CLIENT_WARN("Cubemap faces couldn't be loaded (they must be square images of the same size)");
            return nullptr;
        }
        mCubeMaps[cubeMap] = source;
        return cubeMap;
    }

    std::string TextureLibrary::GetCubeMapImage(const CoreEngine::ICubeMap* cubeMap) const
    {
        const auto it = mCubeMaps.find(cubeMap);
        return it != mCubeMaps.end() ? it->second.Image : std::string();
    }

    CoreEngine::CubemapTextureFiles TextureLibrary::GetCubeMapFaces(const CoreEngine::ICubeMap* cubeMap) const
    {
        const auto it = mCubeMaps.find(cubeMap);
        return it != mCubeMaps.end() ? it->second.Faces : CoreEngine::CubemapTextureFiles();
    }

    CoreEngine::BaseResourceManager* TextureLibrary::GetResourceManager()
    {
        CoreEngine::RendererSystem* renderer = CoreEngine::ECS::SystemManager::GetInstance().GetSystem<CoreEngine::RendererSystem>();
        return renderer != nullptr ? renderer->GetResourceManager() : nullptr;
    }

    bool TextureLibrary::FileExists(const std::string& path)
    {
        return !path.empty() && std::filesystem::exists(std::filesystem::path(std::u8string(path.begin(), path.end())));
    }

    CoreEngine::ICubeMap* TextureLibrary::FindCubeMap(const CubeMapSource& source) const
    {
        for (const auto& [cubeMap, loaded] : mCubeMaps)
        {
            if (loaded.Image == source.Image && SameFaces(loaded.Faces, source.Faces))
            {
                return const_cast<CoreEngine::ICubeMap*>(cubeMap);
            }
        }
        return nullptr;
    }
}
