#include <Editor/Assets/TextureLibrary.hpp>
#include <ECS/SystemManager.hpp>
#include <Logger/Logger.hpp>
#include <Systems/Renderer/RendererSystem.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>
#include <filesystem>

namespace Editor
{
    CoreEngine::BaseResourceManager* TextureLibrary::GetResourceManager() const
    {
        CoreEngine::RendererSystem* renderer = CoreEngine::ECS::SystemManager::GetInstance().GetSystem<CoreEngine::RendererSystem>();
        return renderer != nullptr ? renderer->GetResourceManager() : nullptr;
    }

    CoreEngine::ITexture* TextureLibrary::Load(const std::string& path)
    {
        if (path.empty())
        {
            return nullptr;
        }
        if (!std::filesystem::exists(std::filesystem::path(std::u8string(path.begin(), path.end()))))
        {
            IP_CLIENT_WARN("Texture file '{}' doesn't exist", path);
            return nullptr;
        }

        CoreEngine::BaseResourceManager* resources = GetResourceManager();
        CoreEngine::ITexture* texture = resources != nullptr ? resources->CreateTexture(path) : nullptr;
        if (texture == nullptr)
        {
            IP_CLIENT_WARN("Texture '{}' couldn't be loaded", path);
            return nullptr;
        }
        mPaths[texture] = path;
        return texture;
    }

    std::string TextureLibrary::GetPath(const CoreEngine::ITexture* texture) const
    {
        const auto it = mPaths.find(texture);
        return it != mPaths.end() ? it->second : std::string();
    }
}
