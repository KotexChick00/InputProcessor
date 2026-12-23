#pragma once
#include <Systems/Renderer/Resource/IFrameColorBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameTextureAttachment.hpp>
#include <glad/glad.h>

namespace CoreEngine
{
    // Opengl framebuffer with an RGBA8 color texture and a DEPTH24_STENCIL8 renderbuffer.
    class OpenglFrameColorBuffer : public IFrameColorBuffer
    {
    public:
        // The object lives in the OpenglFrameBufferManager's MemoryChunkManager of this type,
        // so `delete` (also through the interface pointer) gives the block back to it.
        static void* operator new(size_t size);
        static void operator delete(void* memory);

        ~OpenglFrameColorBuffer() override;

        void Bind() override;
        void Unbind() override;

        ViewPortSize GetViewPortSize() const override;
        FrameBufferID GetFrameBufferId() const override;
        // False when Opengl could not create it (e.g. no memory left): the OpenglFrameBufferManager frees it then.
        CORE_FORCE_INLINE bool IsComplete() const { return mIsComplete; }

        IFrameTextureAttachment* GetColorAttachment() override;

    private:
        OpenglFrameColorBuffer(unsigned int width, unsigned int height);

    private:
        GLuint mFbo{0};
        GLuint mTexture{0};
        GLuint mRbo{0};
        unsigned int mWidth{0};
        unsigned int mHeight{0};
        bool mIsComplete{false};
        Unique<OpenglFrameTextureAttachment> mAttachment;

        friend class OpenglFrameBufferManager; // Only the manager creates framebuffers
    };
}
