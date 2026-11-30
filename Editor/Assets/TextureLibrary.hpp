#pragma once
#include <string>
#include <unordered_map>

namespace CoreEngine
{
    class ITexture;
}

namespace Editor
{
    // Image files loaded as textures for the materials. The textures are created and owned by the renderer's resource
    // manager (which also shares one texture per path); the library remembers the file of each so the inspector can
    // show it. The editor is a tool, so it reaches the RendererSystem through the SystemManager.
    class TextureLibrary
    {
    public:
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
