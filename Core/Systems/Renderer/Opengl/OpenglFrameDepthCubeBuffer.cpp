#include <Systems/Renderer/Opengl/OpenglFrameDepthCubeBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameBufferManager.hpp>
#include <Logger/Logger.hpp>
#include <glad/glad.h>

namespace CoreEngine
{
    OpenglFrameDepthCubeBuffer::OpenglFrameDepthCubeBuffer(unsigned int size)
        : mSize(size)
    {
        // Depth cubemap: one depth image per face
        glGenTextures(1, &mDepthCubeMap);
        glBindTexture(GL_TEXTURE_CUBE_MAP, mDepthCubeMap);
        for (unsigned int face = 0; face < CUBE_FACE_COUNT; ++face)
        {
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, GL_DEPTH_COMPONENT24, static_cast<GLsizei>(size), static_cast<GLsizei>(size), 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        }
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);

        glGenFramebuffers(1, &mFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, mFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_CUBE_MAP_POSITIVE_X, mDepthCubeMap, 0);
        // No color attachment: nothing is drawn or read as color
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);

        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        {
            IP_ENGINE_ERROR("Failed to create complete framebuffer (depth cubemap)");
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        mAttachment = new OpenglFrameTextureAttachment(mDepthCubeMap, GL_TEXTURE_CUBE_MAP);
    }

    OpenglFrameDepthCubeBuffer::~OpenglFrameDepthCubeBuffer()
    {
        OpenglFrameBufferManager::GetInstance()->DeleteFrameBuffer(GetFrameBufferId());
        if (mAttachment != nullptr)
        {
            delete mAttachment;
            mAttachment = nullptr;
        }
        if (mDepthCubeMap != 0)
        {
            glDeleteTextures(1, &mDepthCubeMap);
            mDepthCubeMap = 0;
        }
        if (mFbo != 0)
        {
            glDeleteFramebuffers(1, &mFbo);
            mFbo = 0;
        }
    }

    void OpenglFrameDepthCubeBuffer::Bind()
    {
        glBindFramebuffer(GL_FRAMEBUFFER, mFbo);
    }

    void OpenglFrameDepthCubeBuffer::Unbind()
    {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    void OpenglFrameDepthCubeBuffer::BindFace(unsigned int face)
    {
        if (face >= CUBE_FACE_COUNT)
        {
            IP_ENGINE_ERROR("FrameDepthCubeBuffer: face {} out of range (0..5)", face);
            return;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, mFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, mDepthCubeMap, 0);
    }

    ViewPortSize OpenglFrameDepthCubeBuffer::GetViewPortSize() const
    {
        return {mSize, mSize};
    }

    FrameBufferID OpenglFrameDepthCubeBuffer::GetFrameBufferId() const
    {
        return static_cast<FrameBufferID>(mFbo);
    }

    IFrameTextureAttachment* OpenglFrameDepthCubeBuffer::GetDepthAttachment()
    {
        return mAttachment;
    }

    void* OpenglFrameDepthCubeBuffer::operator new(size_t size)
    {
        return OpenglFrameBufferManager::AllocateFrameDepthCubeBufferMemory(size);
    }

    void OpenglFrameDepthCubeBuffer::operator delete(void* memory)
    {
        OpenglFrameBufferManager::FreeFrameDepthCubeBufferMemory(memory);
    }
}
