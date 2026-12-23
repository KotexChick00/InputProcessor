#pragma once
#include <Systems/Renderer/Resource/IFrameMultisampleBuffer.hpp>
#include <glad/glad.h>

namespace CoreEngine
{
    // Opengl framebuffer with a multisampled RGBA8 renderbuffer and a multisampled DEPTH24_STENCIL8 one.
    // Resolve() goes through a single-sample RGBA8 renderbuffer: Opengl averages the samples only into a framebuffer
    // of the same format, and the window's may have another one (e.g. 10 bits per channel).
    class OpenglFrameMultisampleBuffer : public IFrameMultisampleBuffer
    {
    public:
        // The object lives in the OpenglFrameBufferManager's MemoryChunkManager of this type,
        // so `delete` (also through the interface pointer) gives the block back to it.
        static void* operator new(size_t size);
        static void operator delete(void* memory);

        ~OpenglFrameMultisampleBuffer() override;

        void Bind() override;
        void Unbind() override;

        ViewPortSize GetViewPortSize() const override;
        FrameBufferID GetFrameBufferId() const override;
        unsigned int GetSampleCount() const override { return mSampleCount; }
        void Resolve() override;
        // False when Opengl could not create it (e.g. no memory left): the OpenglFrameBufferManager frees it then.
        CORE_FORCE_INLINE bool IsComplete() const { return mIsComplete; }

    private:
        OpenglFrameMultisampleBuffer(unsigned int width, unsigned int height, unsigned int sampleCount);

    private:
        GLuint mFbo{0};
        GLuint mColorRbo{0};
        GLuint mDepthStencilRbo{0};
        GLuint mResolveFbo{0};
        GLuint mResolveColorRbo{0};
        unsigned int mWidth{0};
        unsigned int mHeight{0};
        unsigned int mSampleCount{0};
        bool mIsComplete{false};

        friend class OpenglFrameBufferManager; // Only the manager creates framebuffers
    };
}
