#include <Systems/Renderer/Opengl/OpenglTexture.hpp>
#include <Systems/Renderer/Opengl/OpenglConstantFactory.hpp>
#include <Systems/Renderer/Opengl/OpenglResourceManager.hpp>
#include <Logger/Logger.hpp>
#include <glad/glad.h>

// On Windows stbi_load would open the path with the ANSI code page of the machine. Every path here is UTF-8, the cubemaps'
// too (this file holds the implementation of stb_image for the whole engine).
#define STBI_WINDOWS_UTF8
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

namespace CoreEngine
{

    // Use OpenglConstantFactory for enum conversions

    // --- Constructor & Destructor ---

    OpenglTexture::OpenglTexture(GLuint textId, const TextureConfiguration& sampler)
        : mTextureIdx(textId)
    {
        Config(sampler);
    }

    OpenglTexture::~OpenglTexture()
    {
        if (mTextureIdx != 0)
        {
            OpenglResourceManager::GetInstance()->RemoveTexture(GetTextureId());
            glDeleteTextures(1, &mTextureIdx);
            mTextureIdx = 0;
        }
    }

    // --- Configuration & Binding ---

    void OpenglTexture::Config(const TextureConfiguration& config)
    {
        if (mTextureIdx == 0)
        {
            IP_ENGINE_WARN("Cannot configure an uninitialized texture (ID: 0).");
            return;
        }

        glBindTexture(GL_TEXTURE_2D, mTextureIdx);

        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, OpenglConstantFactory::ToGLEnum(config.WrapSMethod));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, OpenglConstantFactory::ToGLEnum(config.WrapTMethod));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, OpenglConstantFactory::ToGLEnum(config.MinFilter));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, OpenglConstantFactory::ToGLEnum(config.MagFilter));

        glBindTexture(GL_TEXTURE_2D, 0);
    }

    void OpenglTexture::SetTexture(const std::string& samplerName, unsigned int textureIdx, IShader* shader)
    {
        if (mTextureIdx == 0 || shader == nullptr)
        {
            IP_ENGINE_ERROR("Cannot bind a texture to uniform '{}'", samplerName);
            return;
        }

        glActiveTexture(GL_TEXTURE0 + textureIdx);
        glBindTexture(GL_TEXTURE_2D, mTextureIdx);
        shader->Use();
        shader->SetUniform1i(samplerName, static_cast<int>(textureIdx));
    }

    TextureID OpenglTexture::GetTextureId() const
    {
        return static_cast<TextureID>(mTextureIdx);
    }

    GLuint OpenglTexture::GetOpenglId() const
    {
        return mTextureIdx;
    }

    OpenglTexture* OpenglTexture::FromFile(
        const std::string& file, TextureColorSpace colorSpace, const TextureConfiguration& sampler
    )
    {
        stbi_set_flip_vertically_on_load(true);
        int width = 0, height = 0, channels = 0;
        auto* pixels = stbi_load(file.c_str(), &width, &height, &channels, 4);
        if (!pixels)
        {
            IP_ENGINE_ERROR("Failed to load texture '{}'", file);
            return nullptr;
        }
        return Upload(pixels, width, height, colorSpace, sampler);
    }

    OpenglTexture* OpenglTexture::FromMemory(
        const unsigned char* data, unsigned int size, TextureColorSpace colorSpace, const TextureConfiguration& sampler
    )
    {
        if (!data || !size || size > static_cast<unsigned int>(std::numeric_limits<int>::max())) return nullptr;
        stbi_set_flip_vertically_on_load(true);
        int width = 0, height = 0, channels = 0;
        auto* pixels = stbi_load_from_memory(data, static_cast<int>(size), &width, &height, &channels, 4);
        if (!pixels)
        {
            IP_ENGINE_ERROR("Failed to decode embedded texture");
            return nullptr;
        }
        return Upload(pixels, width, height, colorSpace, sampler);
    }

    OpenglTexture* OpenglTexture::FromFloats(unsigned int width, unsigned int height, const float* rg)
    {
        if (width == 0 || height == 0 || rg == nullptr)
        {
            IP_ENGINE_ERROR("Cannot create a float texture of {}x{}", width, height);
            return nullptr;
        }

        GLuint id = 0;
        glGenTextures(1, &id);
        glBindTexture(GL_TEXTURE_2D, id);
        glTexImage2D(
            GL_TEXTURE_2D,
            0,
            GL_RG16F,
            static_cast<GLsizei>(width),
            static_cast<GLsizei>(height),
            0,
            GL_RG,
            GL_FLOAT,
            rg
        );
        glBindTexture(GL_TEXTURE_2D, 0);
        const TextureConfiguration sampler(
            WrapMethod::ClampToEdge, WrapMethod::ClampToEdge, MinFilterMethod::BiLinear, MagFilterMethod::BiLinear
        );
        auto* texture = new OpenglTexture(id, sampler);
        OpenglResourceManager::GetInstance()->InsertTexture(texture);
        return texture;
    }

    OpenglTexture* OpenglTexture::Upload(
        unsigned char* pixels, int width, int height, TextureColorSpace colorSpace, const TextureConfiguration& sampler
    )
    {
        GLuint id = 0;
        glGenTextures(1, &id);
        glBindTexture(GL_TEXTURE_2D, id);
        const GLint format = colorSpace == TextureColorSpace::Srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8;
        glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        glGenerateMipmap(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, 0);
        stbi_image_free(pixels);
        auto* texture = new OpenglTexture(id, sampler);
        OpenglResourceManager::GetInstance()->InsertTexture(texture);
        return texture;
    }

    void* OpenglTexture::operator new(size_t size)
    {
        return OpenglResourceManager::AllocateTextureMemory(size);
    }

    void OpenglTexture::operator delete(void* memory)
    {
        OpenglResourceManager::FreeTextureMemory(memory);
    }
}
