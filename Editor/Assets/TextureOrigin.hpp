#pragma once
#include <Systems/Renderer/Resource/ITexture.hpp>
#include <memory>
#include <string>
#include <vector>

namespace Editor
{
    // Where a texture came from: what the Inspector shows, and what it takes to write the texture to a file again. An
    // ITexture gives back neither its image nor its sampler.
    struct TextureOrigin
    {
        std::string Source; // The image file, or the name of an image embedded in a model
        // The image file embedded in a model; null when Source is a file
        std::shared_ptr<const std::vector<unsigned char>> EmbeddedBytes;
        CoreEngine::TextureConfiguration Sampler;
    };
}
