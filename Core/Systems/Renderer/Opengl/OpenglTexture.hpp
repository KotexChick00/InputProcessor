#pragma once
#include <Systems/Renderer/Resource/ITexture.hpp>
#include <glad/glad.h>

namespace CoreEngine
{
    class OpenglTexture : public ITexture
    {
    public:
        OpenglTexture(GLuint textId);
        ~OpenglTexture();

        // Return the native OpenGL texture id
        GLuint GetOpenglId() const;

        void Config(const TextureConfiguration& config) override;

        TextureID GetTextureId() const override;

    private:
        GLuint mTextureIdx;

    public:
        static OpenglTexture* FromFile(const std::string& file);
        static OpenglTexture* FromMemory(const unsigned char* data, unsigned int size);

    private:
        static OpenglTexture* Upload(unsigned char* pixels, int width, int height);
    };
}
