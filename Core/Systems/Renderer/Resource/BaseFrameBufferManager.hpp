#pragma once
#include <pch.h>
#include <Systems/Renderer/BaseRendererModule.hpp>
#include <Systems/Renderer/Resource/IFrameBuffer.hpp>
#include <Systems/Renderer/Resource/IFrameColorBuffer.hpp>
#include <Systems/Renderer/Resource/IFrameDepthBuffer.hpp>
#include <Systems/Renderer/Resource/IFrameDepthCubeBuffer.hpp>
#include <Systems/Renderer/Resource/IFrameMultisampleBuffer.hpp>

namespace CoreEngine
{
    // Base of every framebuffer manager. GetGlobalMemoryManager() comes from BaseRendererModule.
    class CORE_API BaseFrameBufferManager : public BaseRendererModule
    {
    public:
        virtual ~BaseFrameBufferManager() = default;

        virtual IFrameBuffer* GetFrameBuffer(FrameBufferID frameBufferId) = 0;

        // The manager owns every framebuffer it creates and frees them on shutdown.
        // Every Create function returns null when the framebuffer can't be created (e.g. the GPU has no memory left).
        // Color: RGBA8 color texture + depth/stencil renderbuffer (scene render target, post-process).
        virtual IFrameColorBuffer* CreateColorFrameBuffer(unsigned int width, unsigned int height) = 0;
        // Depth: depth texture, no color output (shadow map, depth pre-pass). No stencil by default: a separate stencil
        // renderbuffer next to a depth texture is a combination drivers may reject, so withStencil makes one texture
        // that holds both (depth 24 bits + stencil 8 bits) instead.
        virtual IFrameDepthBuffer* CreateDepthFrameBuffer(unsigned int width, unsigned int height, bool withStencil = false) = 0;
        // Array of cubeCount depth cubemaps: 6 square depth faces of size x size each, rendered one at a time (point light
        // shadows).
        virtual IFrameDepthCubeBuffer* CreateDepthCubeFrameBuffer(unsigned int size, unsigned int cubeCount) = 0;
        // Multisampled: RGBA8 color + DEPTH24_STENCIL8 renderbuffers with up to sampleCount samples per pixel (the scene,
        // resolved into the window's framebuffer).
        virtual IFrameMultisampleBuffer* CreateMultisampleFrameBuffer(
            unsigned int width, unsigned int height, unsigned int sampleCount
        ) = 0;
    };
}
