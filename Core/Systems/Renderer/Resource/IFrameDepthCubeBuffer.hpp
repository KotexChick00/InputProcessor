#pragma once
#include <pch.h>
#include <Systems/Renderer/Resource/IFrameBuffer.hpp>
#include <Systems/Renderer/Resource/IFrameTextureAttachment.hpp>

namespace CoreEngine
{
    // Number of faces of a cubemap, in the order +X, -X, +Y, -Y, +Z, -Z.
    inline constexpr unsigned int CUBE_FACE_COUNT = 6;

    // Framebuffer whose depth goes to one face of one cubemap of an array at a time, no color output (point light
    // shadows). Every face is GetViewPortSize() (square).
    class CORE_API IFrameDepthCubeBuffer : public IFrameBuffer
    {
    public:
        ~IFrameDepthCubeBuffer() override = default;

        // Binds the framebuffer with the face (0..5: +X, -X, +Y, -Y, +Z, -Z) of a cubemap (0..GetCubeCount() - 1) as its
        // depth target. Bind() keeps the face set last (+X of the first cubemap at first).
        virtual void BindFace(unsigned int cube, unsigned int face) = 0;

        virtual unsigned int GetCubeCount() const = 0;

        // The array of depth cubemaps, owned by the framebuffer (a samplerCubeArray in the shaders).
        virtual IFrameTextureAttachment* GetDepthAttachment() = 0;
    };
}
