#pragma once
#include <pch.h>
#include <Systems/Renderer/Resource/IFrameBuffer.hpp>

namespace CoreEngine
{
    // Framebuffer with several samples per pixel (MSAA): a fragment is shaded once, its coverage and depth are kept per
    // sample. Resolve averages the samples of each pixel into the window's framebuffer.
    class CORE_API IFrameMultisampleBuffer : public IFrameBuffer
    {
    public:
        ~IFrameMultisampleBuffer() override = default;

        // Samples per pixel: what was asked for, at most what the GPU has.
        virtual unsigned int GetSampleCount() const = 0;
        // Writes the color to the window's framebuffer, at the same place, and binds that framebuffer. The window's
        // framebuffer must have one sample per pixel.
        virtual void Resolve() = 0;
    };
}
