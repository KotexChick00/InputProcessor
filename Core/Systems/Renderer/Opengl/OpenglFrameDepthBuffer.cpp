#include <Systems/Renderer/Opengl/OpenglFrameDepthBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameBufferManager.hpp>
#include <Logger/Logger.hpp>
#include <glad/glad.h>

namespace CoreEngine
{
    OpenglFrameDepthBuffer::OpenglFrameDepthBuffer(unsigned int width, unsigned int height)
        : mWidth(width)
        , mHeight(height)
    {
        glGenFramebuffers(1, &mFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, mFbo);

        // Depth texture
        glGenTextures(1, &mDepthTexture);
        glBindTexture(GL_TEXTURE_2D, mDepthTexture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, static_cast<GLsizei>(width), static_cast<GLsizei>(height), 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, mDepthTexture, 0);

        // Stencil renderbuffer
        glGenRenderbuffers(1, &mStencilRbo);
        glBindRenderbuffer(GL_RENDERBUFFER, mStencilRbo);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_STENCIL_INDEX8, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, mStencilRbo);

        // No color attachment: nothing is drawn or read as color
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);

        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        {
            IP_ENGINE_ERROR("Failed to create complete framebuffer (depth)");
        }

        glBindTexture(GL_TEXTURE_2D, 0);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        mAttachment = new OpenglFrameTextureAttachment(mDepthTexture, GL_TEXTURE_2D);
    }

    OpenglFrameDepthBuffer::~OpenglFrameDepthBuffer()
    {
        OpenglFrameBufferManager::GetInstance()->DeleteFrameBuffer(GetFrameBufferId());
        if (mAttachment != nullptr)
        {
            delete mAttachment;
            mAttachment = nullptr;
        }
        if (mDepthTexture != 0)
        {
            glDeleteTextures(1, &mDepthTexture);
            mDepthTexture = 0;
        }
        if (mStencilRbo != 0)
        {
            glDeleteRenderbuffers(1, &mStencilRbo);
            mStencilRbo = 0;
        }
        if (mFbo != 0)
        {
            glDeleteFramebuffers(1, &mFbo);
            mFbo = 0;
        }
    }

    void OpenglFrameDepthBuffer::Bind()
    {
        glBindFramebuffer(GL_FRAMEBUFFER, mFbo);
    }

    void OpenglFrameDepthBuffer::Unbind()
    {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    ViewPortSize OpenglFrameDepthBuffer::GetViewPortSize() const
    {
        return {mWidth, mHeight};
    }

    FrameBufferID OpenglFrameDepthBuffer::GetFrameBufferId() const
    {
        return static_cast<FrameBufferID>(mFbo);
    }

    IFrameTextureAttachment* OpenglFrameDepthBuffer::GetDepthAttachment()
    {
        return mAttachment;
    }

    void* OpenglFrameDepthBuffer::operator new(size_t size)
    {
        return OpenglFrameBufferManager::AllocateFrameDepthBufferMemory(size);
    }

    void OpenglFrameDepthBuffer::operator delete(void* memory)
    {
        OpenglFrameBufferManager::FreeFrameDepthBufferMemory(memory);
    }
}
