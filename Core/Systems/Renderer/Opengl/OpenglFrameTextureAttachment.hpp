#pragma once
#include <Systems/Renderer/Resource/IFrameTextureAttachment.hpp>
#include <glad/glad.h>

namespace CoreEngine
{
    // A texture of an Opengl framebuffer. It doesn't own the texture: its framebuffer deletes it.
    class OpenglFrameTextureAttachment : public IFrameTextureAttachment
    {
    public:
        // The object lives in the OpenglFrameBufferManager's MemoryChunkManager of this type,
        // so `delete` (also through the interface pointer) gives the block back to it.
        static void* operator new(size_t size);
        static void operator delete(void* memory);

        OpenglFrameTextureAttachment(GLuint texId, GLenum target = GL_TEXTURE_2D);
        ~OpenglFrameTextureAttachment() override;

        void SetTexture(const std::string& samplerName, IShader* shader) override;
        void SetTexture(const std::string& samplerName, unsigned int textureIdx, IShader* shader) override;

    private:
        GLuint mTexId{0};
        GLenum mTarget{GL_TEXTURE_2D};
    };
}
