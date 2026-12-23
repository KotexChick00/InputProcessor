#include <Systems/Renderer/Opengl/OpenglFrameMultisampleBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameBufferManager.hpp>
#include <Logger/Logger.hpp>
#include <glad/glad.h>

namespace CoreEngine
{
    OpenglFrameMultisampleBuffer::OpenglFrameMultisampleBuffer(
        unsigned int width, unsigned int height, unsigned int sampleCount
    )
        : mWidth(width)
        , mHeight(height)
    {
        GLint maxSamples = 0;
        glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
        const GLsizei samples = static_cast<GLsizei>(std::min(sampleCount, static_cast<unsigned int>(maxSamples)));

        glGenFramebuffers(1, &mFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, mFbo);

        const auto attach = [&](GLuint& renderbuffer, GLenum format, GLenum attachment) {
            glGenRenderbuffers(1, &renderbuffer);
            glBindRenderbuffer(GL_RENDERBUFFER, renderbuffer);
            glRenderbufferStorageMultisample(
                GL_RENDERBUFFER, samples, format, static_cast<GLsizei>(width), static_cast<GLsizei>(height)
            );
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, attachment, GL_RENDERBUFFER, renderbuffer);
        };
        attach(mColorRbo, GL_RGBA8, GL_COLOR_ATTACHMENT0);
        attach(mDepthStencilRbo, GL_DEPTH24_STENCIL8, GL_DEPTH_STENCIL_ATTACHMENT);

        // The GPU may round the count up
        GLint actualSamples = 0;
        glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_SAMPLES, &actualSamples);
        mSampleCount = static_cast<unsigned int>(actualSamples);

        mIsComplete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        if (mIsComplete)
        {
            // The renderer never clears the stencil: it starts at 0, as in the window's framebuffer
            glClear(GL_STENCIL_BUFFER_BIT);
        }

        glGenFramebuffers(1, &mResolveFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, mResolveFbo);
        glGenRenderbuffers(1, &mResolveColorRbo);
        glBindRenderbuffer(GL_RENDERBUFFER, mResolveColorRbo);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, mResolveColorRbo);
        mIsComplete = mIsComplete && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;

        if (!mIsComplete)
        {
            IP_ENGINE_ERROR("Failed to create complete framebuffer (multisample)");
        }

        glBindRenderbuffer(GL_RENDERBUFFER, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    OpenglFrameMultisampleBuffer::~OpenglFrameMultisampleBuffer()
    {
        OpenglFrameBufferManager::GetInstance()->DeleteFrameBuffer(GetFrameBufferId());
        glDeleteRenderbuffers(1, &mColorRbo);
        glDeleteRenderbuffers(1, &mDepthStencilRbo);
        glDeleteFramebuffers(1, &mFbo);
        glDeleteRenderbuffers(1, &mResolveColorRbo);
        glDeleteFramebuffers(1, &mResolveFbo);
    }

    void OpenglFrameMultisampleBuffer::Bind()
    {
        glBindFramebuffer(GL_FRAMEBUFFER, mFbo);
    }

    void OpenglFrameMultisampleBuffer::Unbind()
    {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    ViewPortSize OpenglFrameMultisampleBuffer::GetViewPortSize() const
    {
        return {mWidth, mHeight};
    }

    FrameBufferID OpenglFrameMultisampleBuffer::GetFrameBufferId() const
    {
        return static_cast<FrameBufferID>(mFbo);
    }

    void OpenglFrameMultisampleBuffer::Resolve()
    {
        const GLint width = static_cast<GLint>(mWidth);
        const GLint height = static_cast<GLint>(mHeight);
        const auto blit = [width, height](GLuint from, GLuint to) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, from);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, to);
            glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        };
        blit(mFbo, mResolveFbo); // The average of the samples
        blit(mResolveFbo, 0);    // A plain copy converts the format
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    void* OpenglFrameMultisampleBuffer::operator new(size_t size)
    {
        return OpenglFrameBufferManager::AllocateFrameMultisampleBufferMemory(size);
    }

    void OpenglFrameMultisampleBuffer::operator delete(void* memory)
    {
        OpenglFrameBufferManager::FreeFrameMultisampleBufferMemory(memory);
    }
}
