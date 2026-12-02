#pragma once
#include <Systems/Renderer/Resource/IFrameDepthBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameTextureAttachment.hpp>
#include <glad/glad.h>

namespace CoreEngine
{
    // Opengl framebuffer with a DEPTH_COMPONENT24 texture and a STENCIL_INDEX8 renderbuffer, no color output.
    class OpenglFrameDepthBuffer : public IFrameDepthBuffer
    {
    public:
        // The object lives in the OpenglFrameBufferManager's MemoryChunkManager of this type,
        // so `delete` (also through the interface pointer) gives the block back to it.
        static void* operator new(size_t size);
        static void operator delete(void* memory);

        ~OpenglFrameDepthBuffer() override;

        void Bind() override;
        void Unbind() override;

        ViewPortSize GetViewPortSize() const override;
        FrameBufferID GetFrameBufferId() const override;

        IFrameTextureAttachment* GetDepthAttachment() override;

    private:
        OpenglFrameDepthBuffer(unsigned int width, unsigned int height);

    private:
        GLuint mFbo{0};
        GLuint mDepthTexture{0};
        GLuint mStencilRbo{0};
        unsigned int mWidth{0};
        unsigned int mHeight{0};
        OpenglFrameTextureAttachment* mAttachment{nullptr};

        friend class OpenglFrameBufferManager; // Only the manager creates framebuffers
    };
}
