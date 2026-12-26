#pragma once
#include "../../ActiveAssert.hpp"
#include "GltfMaterialApplication.hpp"
#include <glad/glad.h>
#include <Application/Application.hpp>
#include <ECS/ECS.hpp>
#include <Systems/Renderer/RendererSystem.hpp>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

// The color space an image is loaded with: Srgb makes the GPU decode it, Linear gives the shader the stored numbers. One
// file may be both a color and data, so each color space has its own texture.
class TextureColorSpaceApplication : public CoreEngine::Application
{
public:
    explicit TextureColorSpaceApplication(CoreEngine::ApplicationConfiguration& config)
        : Application(config)
    { }
    bool checked = false;

    static GLint FormatOf(const CoreEngine::ITexture* texture)
    {
        assert(texture);
        GLint format = 0;
        glBindTexture(GL_TEXTURE_2D, texture->GetTextureId());
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
        glBindTexture(GL_TEXTURE_2D, 0);
        assert(glGetError() == GL_NO_ERROR);
        return format;
    }

    void OnInitClient() override
    {
        using CoreEngine::TextureColorSpace;
        auto* resources = GltfMaterialApplication::GetRenderer()->GetResourceManager();
        const std::string file = TEST_ASSET_DIR "/features/textures/texture.png";

        CoreEngine::ITexture* stored = resources->CreateTexture(file); // What Phong uses: the numbers of the image
        CoreEngine::ITexture* decoded = resources->CreateTexture(file, TextureColorSpace::Srgb);
        assert(FormatOf(stored) == GL_RGBA8 && FormatOf(decoded) == GL_SRGB8_ALPHA8);
        assert(resources->CreateTexture(file, TextureColorSpace::Linear) == stored);
        assert(resources->CreateTexture(file, TextureColorSpace::Srgb) == decoded);

        // Freeing one leaves the other, and the next request makes a new one
        delete decoded;
        assert(resources->CreateTexture(file) == stored && FormatOf(stored) == GL_RGBA8);
        assert(FormatOf(resources->CreateTexture(file, TextureColorSpace::Srgb)) == GL_SRGB8_ALPHA8);

        std::ifstream stream(file, std::ios::binary);
        const std::vector<unsigned char> bytes{
            std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
        const auto size = static_cast<unsigned int>(bytes.size());
        assert(FormatOf(resources->CreateTextureFromMemory(bytes.data(), size)) == GL_RGBA8);
        assert(
            FormatOf(resources->CreateTextureFromMemory(bytes.data(), size, TextureColorSpace::Srgb)) == GL_SRGB8_ALPHA8
        );
        checked = true;
    }

    void OnLoopClient() override { RequestClose(); }
};
