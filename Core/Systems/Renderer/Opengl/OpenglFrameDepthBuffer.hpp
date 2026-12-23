#pragma once
#include <Systems/Renderer/Resource/IFrameDepthBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameTextureAttachment.hpp>
#include <glad/glad.h>

namespace CoreEngine
{
    // Opengl framebuffer with a DEPTH_COMPONENT24 texture, no color output. With stencil the texture is DEPTH24_STENCIL8
    // (attached as DEPTH_STENCIL_ATTACHMENT): a stencil renderbuffer next to a depth texture isn't supported everywhere.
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
        // False when Opengl could not create it (e.g. no memory left): the OpenglFrameBufferManager frees it then.
        CORE_FORCE_INLINE bool IsComplete() const { return mIsComplete; }

        IFrameTextureAttachment* GetDepthAttachment() override;
        bool HasStencil() const override;

    private:
        OpenglFrameDepthBuffer(unsigned int width, unsigned int height, bool withStencil);

    private:
        GLuint mFbo{0};
        GLuint mDepthTexture{0};
        unsigned int mWidth{0};
        unsigned int mHeight{0};
        bool mHasStencil{false};
        bool mIsComplete{false};
        Unique<OpenglFrameTextureAttachment> mAttachment;

        friend class OpenglFrameBufferManager; // Only the manager creates framebuffers
    };
}
