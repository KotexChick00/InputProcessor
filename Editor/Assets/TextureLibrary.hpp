#pragma once
#include <Editor/Assets/TextureOrigin.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>
#include <string>
#include <unordered_map>

namespace Editor
{
    // Image files loaded as textures for the materials and as cubemaps for the skyboxes. They are created and owned by
    // the renderer's resource manager (which also shares one texture per path); the library remembers the file(s) of
    // each so the inspectors can show them, and shares one cubemap per source. The editor is a tool, so it reaches the
    // RendererSystem through the SystemManager: the rest of the editor (e.g. the model import) asks the library for the
    // resource manager.
    class TextureLibrary
    {
    public:
        // The renderer's resource manager (owns the textures, buffers and shaders), null when there is no renderer.
        static CoreEngine::BaseResourceManager* GetResourceManager();
        // The texture of the file (loaded on the first call), null (logged) when it can't be loaded. One file has a texture
        // for each color space: Srgb for the colors of a PBR material, Linear for its other maps and for Phong.
        CoreEngine::ITexture* Load(
            const std::string& path, CoreEngine::TextureColorSpace colorSpace = CoreEngine::TextureColorSpace::Linear
        );
        // A texture decoded from an image file held in memory (png, jpg, ... e.g. embedded in a model), shown as
        // label and shared by label (decoded on the first call); null (logged) when it can't be decoded.
        CoreEngine::ITexture* LoadFromMemory(const std::string& label, const unsigned char* data, unsigned int size);
        // Remembers where a texture created elsewhere (the model importer asks the resource manager itself) came from,
        // so GetPath and GetOrigin find it. Keeps what it already knows; ignores a null texture or an empty source.
        void Register(const CoreEngine::ITexture* texture, const std::string& source, const TextureOrigin& origin = {});
        // The file a texture was loaded from, empty when unknown (or null).
        std::string GetPath(const CoreEngine::ITexture* texture) const;
        // The rest of what Register was told, for File > Export Scene; the default when unknown (or null).
        TextureOrigin GetOrigin(const CoreEngine::ITexture* texture) const;

        // A cubemap from one image holding the six faces (cross or 2:1 panorama, recognized by its layout), null
        // (logged) when it can't be loaded.
        CoreEngine::ICubeMap* LoadCubeMap(const std::string& image);
        // A cubemap from one image per face (every path must be set), null (logged) when it can't be loaded.
        CoreEngine::ICubeMap* LoadCubeMap(const CoreEngine::CubemapTextureFiles& faces);
        // Where a cubemap came from: its single image (empty when made of faces), or its six faces (empty paths when
        // made from one image). Both empty when unknown.
        std::string GetCubeMapImage(const CoreEngine::ICubeMap* cubeMap) const;
        CoreEngine::CubemapTextureFiles GetCubeMapFaces(const CoreEngine::ICubeMap* cubeMap) const;

        // Forgets the textures and cubemaps (before the renderer frees them).
        void Clear()
        {
            mTextures.clear();
            mCubeMaps.clear();
        }

    private:
        struct TextureSource
        {
            std::string Path; // File, or the label of an image held in memory
            TextureOrigin Origin;
        };

        struct CubeMapSource
        {
            std::string Image;                     // Single image, or empty
            CoreEngine::CubemapTextureFiles Faces; // One file per face, or empty paths
        };

        static bool FileExists(const std::string& path);
        // The cubemap already loaded from that source, null when none.
        CoreEngine::ICubeMap* FindCubeMap(const CubeMapSource& source) const;

    private:
        std::unordered_map<const CoreEngine::ITexture*, TextureSource> mTextures;
        std::unordered_map<const CoreEngine::ICubeMap*, CubeMapSource> mCubeMaps;
    };
}
