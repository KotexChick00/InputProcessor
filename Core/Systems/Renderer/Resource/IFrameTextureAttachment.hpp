#pragma once
#include <pch.h>
#include <Systems/Renderer/Resource/IShader.hpp>

namespace CoreEngine
{
    // A texture rendered by a framebuffer (its color or depth output), to sample in a shader.
    // Owned by its framebuffer.
    class CORE_API IFrameTextureAttachment
    {
    public:
        virtual ~IFrameTextureAttachment() = default;

        // Binds the texture to unit 0 (or textureIdx) and points the shader's sampler at it.
        virtual void SetTexture(const std::string& samplerName, IShader* shader) = 0;
        virtual void SetTexture(const std::string& samplerName, unsigned int textureIdx, IShader* shader) = 0;
    };
}
