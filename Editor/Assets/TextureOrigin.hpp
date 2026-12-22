#pragma once
#include <Systems/Renderer/Resource/ITexture.hpp>
#include <memory>
#include <vector>

namespace Editor
{
    // What it takes to write a texture to a file again, besides its source: an ITexture gives back neither its image
    // nor its sampler.
    struct TextureOrigin
    {
        std::shared_ptr<const std::vector<unsigned char>> EmbeddedBytes; // The image file embedded in a model; null when the source is a file
        CoreEngine::TextureConfiguration Sampler;
    };
}
