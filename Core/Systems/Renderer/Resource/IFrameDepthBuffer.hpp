#pragma once
#include <pch.h>
#include <Systems/Renderer/Resource/IFrameBuffer.hpp>
#include <Systems/Renderer/Resource/IFrameTextureAttachment.hpp>

namespace CoreEngine
{
    // Framebuffer with a depth texture and a stencil renderbuffer, no color output (shadow map, depth pre-pass).
    class CORE_API IFrameDepthBuffer : public IFrameBuffer
    {
    public:
        ~IFrameDepthBuffer() override = default;

        // The depth texture, owned by the framebuffer.
        virtual IFrameTextureAttachment* GetDepthAttachment() = 0;
    };
}
