#pragma once
#include <iostream>
#include <Systems/Renderer/Resource/ICubeMap.hpp>
#include <Systems/Renderer/Resource/CubeMapLayout/CubeMapImageTypes.hpp>
#include <glad/glad.h>

namespace CoreEngine
{
    struct CubeMapFiles
    {
        std::string Front;
        std::string Back;
        std::string Left;
        std::string Right;
        std::string Top;
        std::string Bottom;
    };

    class OpenglCubeMap : public ICubeMap
    {
    public:
        // The object lives in the OpenglResourceManager's MemoryChunkManager of this type,
        // so `delete` (also through the interface pointer) gives the block back to it.
        static void* operator new(size_t size);
        static void operator delete(void* memory);

        ~OpenglCubeMap();

        void Config(const CubeMapConfiguration& configuration) override;
        void SetCubeMap(const std::string& samplerName, IShader* shader) override;
        void SetCubeMap(const std::string& samplerName, unsigned int textureIdx, IShader* shader) override;

        CubeMapID GetCubeMapId() const override;
        bool IsLinear() const override;
        bool ReadFaces(unsigned int maxSize, CubeMapHdrFaces& faces) const override;

    private:
        OpenglCubeMap(GLuint cubemapId, int size, int levelCount, int channels, bool isLinear);

        GLuint mCubemapId;
        int mSize;       // Width of a face of mip level 0, in texels
        int mLevelCount; // Mip levels
        int mChannels;   // 1: grey, stored in the red channel
        bool mIsLinear;

    public:
        // One image per face; they must be square, of the same size. Null (logged) on failure.
        static OpenglCubeMap* FromFiles(CubeMapFiles cubemapFiles);
        // Uploads decoded faces (with mipmaps). Null (logged) when faces isn't valid.
        static OpenglCubeMap* FromFaces(const CubeMapFaceImages& faces);
        // The same from faces in linear light, stored as half floats.
        static OpenglCubeMap* FromHdrFaces(const CubeMapHdrFaces& faces);
        // BaseResourceManager::CreatePrefilteredCubeMap, with the program of DEFAULT_ENVIRONMENT_FILTER_*_SHADER.
        static OpenglCubeMap* CreatePrefiltered(const ICubeMap& source, IShader& filterShader);
    };
}