#pragma once
#include <pch.h>
#include <Logger/Logger.hpp>
#include <Systems/Renderer/BaseRendererModule.hpp>
#include <Systems/Renderer/Resource/IVertexBuffer.hpp>
#include <Systems/Renderer/Resource/IIndexBuffer.hpp>
#include <Systems/Renderer/Resource/ITexture.hpp>
#include <Systems/Renderer/Resource/IShader.hpp>
#include <Systems/Renderer/Resource/ICubeMap.hpp>
#include <Systems/Renderer/Resource/IUniformBuffer.hpp>
#include <Systems/Renderer/Resource/CubeMapLayout/CubeMapImageTypes.hpp>

namespace CoreEngine
{

    struct CubemapTextureFiles
    {
        std::string Front;
        std::string Back;
        std::string Bot;
        std::string Top;
        std::string Left;
        std::string Right;
    };

    // Base of every resource manager. GetGlobalMemoryManager() comes from BaseRendererModule.
    class CORE_API BaseResourceManager : public BaseRendererModule
    {
    public:
        virtual ~BaseResourceManager() = default;

        virtual IVertexBuffer* GetVertexBuffer(VertexBufferID vertexBufferId) = 0;
        virtual IIndexBuffer* GetIndexBuffer(IndexBufferID indexBufferId) = 0;
        virtual IShader* GetShader(ShaderID shaderId) = 0;
        virtual ITexture* GetTexture(TextureID textureId) = 0;
        virtual ICubeMap* GetCubeMap(CubeMapID cubeMap) = 0;
        virtual IUniformBuffer* GetUniformBuffer(UniformBufferID uniformBufferId) = 0;

        virtual IVertexBuffer* CreateVertexBuffer() = 0;
        virtual IIndexBuffer* CreateIndexBuffer() = 0;
        virtual IShader* CreateShaderFromSources(const std::string& vertexSource, const std::string& fragmentSource) = 0;
        virtual IShader* CreateShaderFromFiles(const std::string& vertexFile, const std::string& fragmentFile) = 0;
        // The image file (a UTF-8 path) as a texture, the same one for every call with the same file, color space and
        // sampler. Null (logged) when it can't be loaded.
        virtual ITexture* CreateTexture(
            const std::string& file,
            TextureColorSpace colorSpace = TextureColorSpace::Linear,
            const TextureConfiguration& sampler = {}
        ) = 0;
        // An image file held in memory as a texture, a new one for every call. Null (logged) when it can't be decoded.
        virtual ITexture* CreateTextureFromMemory(
            const unsigned char* data,
            unsigned int size,
            TextureColorSpace colorSpace = TextureColorSpace::Linear,
            const TextureConfiguration& sampler = {}
        ) = 0;
        // One image file per face (square, all the same size). Null (logged) when a face can't be loaded.
        virtual ICubeMap* CreateCubeMap(const CubemapTextureFiles& textureFiles) = 0;
        // One image file holding the six faces, its layout recognized by the CubeMapLayoutChain (horizontal cross 4:3,
        // vertical cross 3:4, equirectangular panorama 2:1). Null (logged) when it can't be loaded or recognized.
        virtual ICubeMap* CreateCubeMapFromFile(const std::string& file) = 0;
        // The six faces already decoded (used by the ICubeMapLayoutHandlers). Null when faces isn't valid.
        virtual ICubeMap* CreateCubeMapFromFaces(const CubeMapFaceImages& faces) = 0;
        // The same from faces in linear light, kept as floats (with mipmaps). Null when faces isn't valid.
        virtual ICubeMap* CreateCubeMapFromHdrFaces(const CubeMapHdrFaces& faces) = 0;
        // source filtered with the lobe of the PBR shader's specular term, for the environment lighting (Real-Time
        // Rendering 4, 10.5.1): mip level 0 is a mirror, the last one roughness 1, the ones between spread evenly. Linear.
        virtual ICubeMap* CreatePrefilteredCubeMap(ICubeMap& source) = 0;
        // A width x height table of two floats per texel (rg, rows from v = 0), filtered bilinearly and clamped to its
        // edges. Null when it can't be created.
        virtual ITexture* CreateFloatTexture(unsigned int width, unsigned int height, const float* rg) = 0;
        virtual IUniformBuffer* CreateUniformBuffer() = 0;
        // Framebuffers are created by BaseFrameBufferManager (RendererSystem::GetFrameBufferManager()).
    };
}
