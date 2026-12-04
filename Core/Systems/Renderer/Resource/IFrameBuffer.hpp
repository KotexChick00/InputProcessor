#pragma once
#include <pch.h>

namespace CoreEngine
{
    typedef unsigned int FrameBufferID;

    struct CORE_API ViewPortSize
    {
        unsigned int Width;
        unsigned int Height;
    };

    // Base of every framebuffer: an off-screen render target. Its output is reached through the derived
    // interfaces, IFrameColorBuffer (color texture) and IFrameDepthBuffer (depth texture).
    class CORE_API IFrameBuffer
    {
    public:
        virtual ~IFrameBuffer() = default;

        // Draws go to this framebuffer until Unbind (back to the window's framebuffer).
        virtual void Bind() = 0;
        virtual void Unbind() = 0;

        virtual ViewPortSize GetViewPortSize() const = 0;
        virtual FrameBufferID GetFrameBufferId() const = 0;
    };
}
