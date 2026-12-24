#pragma once
#include <Systems/Renderer/Resource/ITexture.hpp>
#include <glad/glad.h>

namespace CoreEngine
{
    class OpenglTexture : public ITexture
    {
    public:
        // The object lives in the OpenglResourceManager's MemoryChunkManager of this type,
        // so `delete` (also through the interface pointer) gives the block back to it.
        static void* operator new(size_t size);
        static void operator delete(void* memory);

        OpenglTexture(GLuint textId, const TextureConfiguration& sampler);
        ~OpenglTexture();

        // Return the native OpenGL texture id
        GLuint GetOpenglId() const;

        void Config(const TextureConfiguration& config) override;
        void SetTexture(const std::string& samplerName, unsigned int textureIdx, IShader* shader) override;

        TextureID GetTextureId() const override;

    private:
        GLuint mTextureIdx;

    public:
        // file: a UTF-8 path
        static OpenglTexture* FromFile(
            const std::string& file, TextureColorSpace colorSpace, const TextureConfiguration& sampler
        );
        // BaseResourceManager::CreateFloatTexture
        static OpenglTexture* FromFloats(unsigned int width, unsigned int height, const float* rg);
        static OpenglTexture* FromMemory(
            const unsigned char* data,
            unsigned int size,
            TextureColorSpace colorSpace,
            const TextureConfiguration& sampler
        );

    private:
        static OpenglTexture* Upload(
            unsigned char* pixels,
            int width,
            int height,
            TextureColorSpace colorSpace,
            const TextureConfiguration& sampler
        );
    };
}
