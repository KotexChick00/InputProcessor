#pragma once
#include "../../ActiveAssert.hpp"
#include "GltfMaterialApplication.hpp"
#include <glad/glad.h>
#include <Application/Application.hpp>
#include <ECS/ECS.hpp>
#include <Systems/Renderer/RendererSystem.hpp>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

// One texture per file, color space and sampler, each really sampled the way it was asked for; and a file whose path has
// letters outside ASCII.
class TextureSamplerApplication : public CoreEngine::Application
{
public:
    explicit TextureSamplerApplication(CoreEngine::ApplicationConfiguration& config)
        : Application(config)
    { }
    bool checked = false;

    static bool HasSampler(
        const CoreEngine::ITexture* texture, GLint wrapS, GLint wrapT, GLint minFilter, GLint magFilter
    )
    {
        assert(texture);
        glBindTexture(GL_TEXTURE_2D, texture->GetTextureId());
        const auto get = [](GLenum name) {
            GLint value = 0;
            glGetTexParameteriv(GL_TEXTURE_2D, name, &value);
            return value;
        };
        const bool isSame = get(GL_TEXTURE_WRAP_S) == wrapS && get(GL_TEXTURE_WRAP_T) == wrapT &&
            get(GL_TEXTURE_MIN_FILTER) == minFilter && get(GL_TEXTURE_MAG_FILTER) == magFilter;
        glBindTexture(GL_TEXTURE_2D, 0);
        assert(glGetError() == GL_NO_ERROR);
        return isSame;
    }

    void OnInitClient() override
    {
        using namespace CoreEngine;
        BaseResourceManager* resources = GltfMaterialApplication::GetRenderer()->GetResourceManager();
        const std::string file = TEST_ASSET_DIR "/features/textures/texture.png";
        const TextureConfiguration clamped(
            WrapMethod::ClampToEdge, WrapMethod::MirroedRepeat, MinFilterMethod::Nearest, MagFilterMethod::Nearest
        );

        const ITexture* repeated = resources->CreateTexture(file);
        const ITexture* sampled = resources->CreateTexture(file, TextureColorSpace::Linear, clamped);
        assert(sampled != repeated);
        assert(HasSampler(sampled, GL_CLAMP_TO_EDGE, GL_MIRRORED_REPEAT, GL_NEAREST, GL_NEAREST));
        assert(HasSampler(repeated, GL_REPEAT, GL_REPEAT, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR));
        assert(resources->CreateTexture(file, TextureColorSpace::Linear, clamped) == sampled);
        assert(resources->CreateTexture(file) == repeated);
        assert(resources->CreateTexture(file, TextureColorSpace::Srgb, clamped) != sampled);

        std::ifstream stream(file, std::ios::binary);
        const std::vector<unsigned char> bytes{
            std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
        const ITexture* embedded = resources->CreateTextureFromMemory(
            bytes.data(), static_cast<unsigned int>(bytes.size()), TextureColorSpace::Linear, clamped
        );
        assert(HasSampler(embedded, GL_CLAMP_TO_EDGE, GL_MIRRORED_REPEAT, GL_NEAREST, GL_NEAREST));

        // "ảnh gỗ" in UTF-8, as the Editor and the importers pass it. (A machine whose own code page is UTF-8 opens it
        // even without STBI_WINDOWS_UTF8.)
        const std::filesystem::path folder =
            std::filesystem::temp_directory_path() / std::filesystem::path(u8"ip_\u1EA3nh g\u1ED7");
        std::filesystem::create_directories(folder);
        std::filesystem::copy_file(file, folder / "a.png", std::filesystem::copy_options::overwrite_existing);
        const std::u8string path = (folder / "a.png").u8string();
        const ITexture* named = resources->CreateTexture(std::string(path.begin(), path.end()));
        std::filesystem::remove_all(folder);
        assert(named);
        checked = true;
    }

    void OnLoopClient() override { RequestClose(); }
};
