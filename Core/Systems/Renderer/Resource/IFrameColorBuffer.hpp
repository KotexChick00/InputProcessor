#pragma once
#include <pch.h>
#include <Systems/Renderer/Resource/IFrameBuffer.hpp>
#include <Systems/Renderer/Resource/IFrameTextureAttachment.hpp>

namespace CoreEngine
{
    // Framebuffer with an RGBA8 color texture and a depth/stencil renderbuffer (scene render target, post-process).
    class CORE_API IFrameColorBuffer : public IFrameBuffer
    {
    public:
        ~IFrameColorBuffer() override = default;

        // The color texture, owned by the framebuffer.
        virtual IFrameTextureAttachment* GetColorAttachment() = 0;
    };
}
