#pragma once
#include <string>
#include <unordered_map>

namespace CoreEngine
{
    class BaseResourceManager;
    class ITexture;
}

namespace Editor
{
    // Image files loaded as textures for the materials. The textures are created and owned by the renderer's resource
    // manager (which also shares one texture per path); the library remembers the file of each so the inspector can
    // show it. The editor is a tool, so this is the one place of the Assets layer that reaches the RendererSystem
    // through the SystemManager: the rest of the editor (e.g. the model import) asks the library for the resource manager.
    class TextureLibrary
    {
    public:
        // The renderer's resource manager (owns the textures, buffers and shaders), null when there is no renderer.
        CoreEngine::BaseResourceManager* GetResourceManager() const;
        // The texture of the file (loaded on the first call), null (logged) when it can't be loaded.
        CoreEngine::ITexture* Load(const std::string& path);
        // The file a texture was loaded from, empty when unknown (or null).
        std::string GetPath(const CoreEngine::ITexture* texture) const;
        // Forgets the textures (before the renderer frees them).
        void Clear() { mPaths.clear(); }

    private:
        std::unordered_map<const CoreEngine::ITexture*, std::string> mPaths;
    };
}
