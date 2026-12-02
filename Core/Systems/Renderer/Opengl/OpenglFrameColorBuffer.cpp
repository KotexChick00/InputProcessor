#include <Systems/Renderer/Opengl/OpenglFrameColorBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameBufferManager.hpp>
#include <Logger/Logger.hpp>
#include <glad/glad.h>

namespace CoreEngine
{
    OpenglFrameColorBuffer::OpenglFrameColorBuffer(unsigned int width, unsigned int height)
        : mWidth(width)
        , mHeight(height)
    {
        glGenFramebuffers(1, &mFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, mFbo);

        // Color texture
        glGenTextures(1, &mTexture);
        glBindTexture(GL_TEXTURE_2D, mTexture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(width), static_cast<GLsizei>(height), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mTexture, 0);

        // Depth + stencil renderbuffer
        glGenRenderbuffers(1, &mRbo);
        glBindRenderbuffer(GL_RENDERBUFFER, mRbo);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, mRbo);

        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        {
            IP_ENGINE_ERROR("Failed to create complete framebuffer (color)");
        }

        glBindTexture(GL_TEXTURE_2D, 0);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        mAttachment = new OpenglFrameTextureAttachment(mTexture, GL_TEXTURE_2D);
    }

    OpenglFrameColorBuffer::~OpenglFrameColorBuffer()
    {
        OpenglFrameBufferManager::GetInstance()->DeleteFrameBuffer(GetFrameBufferId());
        if (mAttachment != nullptr)
        {
            delete mAttachment;
            mAttachment = nullptr;
        }
        if (mTexture != 0)
        {
            glDeleteTextures(1, &mTexture);
            mTexture = 0;
        }
        if (mRbo != 0)
        {
            glDeleteRenderbuffers(1, &mRbo);
            mRbo = 0;
        }
        if (mFbo != 0)
        {
            glDeleteFramebuffers(1, &mFbo);
            mFbo = 0;
        }
    }

    void OpenglFrameColorBuffer::Bind()
    {
        glBindFramebuffer(GL_FRAMEBUFFER, mFbo);
    }

    void OpenglFrameColorBuffer::Unbind()
    {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    ViewPortSize OpenglFrameColorBuffer::GetViewPortSize() const
    {
        return {mWidth, mHeight};
    }

    FrameBufferID OpenglFrameColorBuffer::GetFrameBufferId() const
    {
        return static_cast<FrameBufferID>(mFbo);
    }

    IFrameTextureAttachment* OpenglFrameColorBuffer::GetColorAttachment()
    {
        return mAttachment;
    }

    void* OpenglFrameColorBuffer::operator new(size_t size)
    {
        return OpenglFrameBufferManager::AllocateFrameColorBufferMemory(size);
    }

    void OpenglFrameColorBuffer::operator delete(void* memory)
    {
        OpenglFrameBufferManager::FreeFrameColorBufferMemory(memory);
    }
}
