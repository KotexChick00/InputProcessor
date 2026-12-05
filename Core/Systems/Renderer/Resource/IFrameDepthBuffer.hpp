#pragma once
#include <pch.h>
#include <Systems/Renderer/Resource/IFrameBuffer.hpp>
#include <Systems/Renderer/Resource/IFrameTextureAttachment.hpp>

namespace CoreEngine
{
    // Framebuffer with a depth texture and no color output (shadow map, depth pre-pass). It has no stencil unless it
    // was created with one (BaseFrameBufferManager::CreateDepthFrameBuffer, withStencil): then the same texture also
    // holds the stencil, so the texture can still be sampled as depth.
    class CORE_API IFrameDepthBuffer : public IFrameBuffer
    {
    public:
        ~IFrameDepthBuffer() override = default;

        // The depth texture (depth and stencil together when HasStencil()), owned by the framebuffer.
        virtual IFrameTextureAttachment* GetDepthAttachment() = 0;
        // True when the framebuffer has a stencil buffer (created with withStencil).
        virtual bool HasStencil() const = 0;
    };
}
