#include <Systems/Renderer/Opengl/OpenglFrameDepthCubeBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameBufferManager.hpp>
#include <Logger/Logger.hpp>
#include <glad/glad.h>

namespace CoreEngine
{
    OpenglFrameDepthCubeBuffer::OpenglFrameDepthCubeBuffer(unsigned int size, unsigned int cubeCount)
        : mSize(size)
        , mCubeCount(cubeCount)
    {
        // Cubemap array: its layers are the faces, 6 per cubemap
        glGenTextures(1, &mDepthCubeMaps);
        glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY, mDepthCubeMaps);
        glTexImage3D(GL_TEXTURE_CUBE_MAP_ARRAY, 0, GL_DEPTH_COMPONENT24, static_cast<GLsizei>(size), static_cast<GLsizei>(size), static_cast<GLsizei>(cubeCount * CUBE_FACE_COUNT), 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY, 0);

        glGenFramebuffers(1, &mFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, mFbo);
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, mDepthCubeMaps, 0, 0);
        // No color attachment: nothing is drawn or read as color
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);

        mIsComplete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        if (!mIsComplete)
        {
            IP_ENGINE_ERROR("Failed to create complete framebuffer (depth cubemap array)");
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        mAttachment.reset(new OpenglFrameTextureAttachment(mDepthCubeMaps, GL_TEXTURE_CUBE_MAP_ARRAY));
    }

    OpenglFrameDepthCubeBuffer::~OpenglFrameDepthCubeBuffer()
    {
        OpenglFrameBufferManager::GetInstance()->DeleteFrameBuffer(GetFrameBufferId());
        mAttachment.reset(); // Before the texture it wraps goes away
        if (mDepthCubeMaps != 0)
        {
            glDeleteTextures(1, &mDepthCubeMaps);
            mDepthCubeMaps = 0;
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

    void OpenglFrameDepthCubeBuffer::BindFace(unsigned int cube, unsigned int face)
    {
        if (cube >= mCubeCount || face >= CUBE_FACE_COUNT)
        {
            IP_ENGINE_ERROR("FrameDepthCubeBuffer: face {} of cubemap {} out of range (6 faces, {} cubemaps)", face, cube, mCubeCount);
            return;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, mFbo);
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, mDepthCubeMaps, 0, static_cast<GLint>(cube * CUBE_FACE_COUNT + face));
    }

    unsigned int OpenglFrameDepthCubeBuffer::GetCubeCount() const
    {
        return mCubeCount;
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
        return mAttachment.get();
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
