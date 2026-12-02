#include <Systems/Renderer/Opengl/OpenglFrameTextureAttachment.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameBufferManager.hpp>
#include <Logger/Logger.hpp>
#include <glad/glad.h>

namespace CoreEngine
{
    OpenglFrameTextureAttachment::OpenglFrameTextureAttachment(GLuint texId, GLenum target)
        : mTexId(texId)
        , mTarget(target)
    {
    }

    OpenglFrameTextureAttachment::~OpenglFrameTextureAttachment()
    {
        // The texture belongs to the framebuffer, which deletes it
        mTexId = 0;
    }

    void OpenglFrameTextureAttachment::SetTexture(const std::string& samplerName, IShader* shader)
    {
        SetTexture(samplerName, 0, shader);
    }

    void OpenglFrameTextureAttachment::SetTexture(const std::string& samplerName, unsigned int textureIdx, IShader* shader)
    {
        if (mTexId == 0)
        {
            IP_ENGINE_ERROR("FrameTextureAttachment: invalid texture id (0) for sampler '{}'", samplerName);
            return;
        }
        if (shader == nullptr)
        {
            IP_ENGINE_ERROR("FrameTextureAttachment: shader is null when binding sampler '{}'", samplerName);
            return;
        }

        glActiveTexture(GL_TEXTURE0 + textureIdx);
        glBindTexture(mTarget, mTexId);
        shader->Use();
        shader->SetUniform1i(samplerName, static_cast<int>(textureIdx));
    }

    void* OpenglFrameTextureAttachment::operator new(size_t size)
    {
        return OpenglFrameBufferManager::AllocateAttachmentMemory(size);
    }

    void OpenglFrameTextureAttachment::operator delete(void* memory)
    {
        OpenglFrameBufferManager::FreeAttachmentMemory(memory);
    }
}
