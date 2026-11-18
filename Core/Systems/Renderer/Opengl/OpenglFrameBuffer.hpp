#pragma once
#include <Systems/Renderer/Resource/IFrameBuffer.hpp>
#include <glad/glad.h>

namespace CoreEngine
{
    class OpenglFrameTextureAttachment : public IFrameTextureAttachment
    {
    public:
        // The object lives in the OpenglFrameBufferManager's MemoryChunkManager of this type,
        // so `delete` (also through the interface pointer) gives the block back to it.
        static void* operator new(size_t size);
        static void operator delete(void* memory);

        OpenglFrameTextureAttachment(GLuint texId, GLenum target = GL_TEXTURE_2D);
        ~OpenglFrameTextureAttachment();

        void SetTexture(const std::string& samplerName, IShader* shader) override;
        void SetTexture(const std::string& samplerName, unsigned int textureIdx, IShader* shader) override;

    private:
        GLuint mTexId{0};
        GLenum mTarget{GL_TEXTURE_2D};
    };

    class OpenglColorFrameBuffer : public IFrameBuffer
    {
    public:
        // The object lives in the OpenglFrameBufferManager's MemoryChunkManager of this type,
        // so `delete` (also through the interface pointer) gives the block back to it.
        static void* operator new(size_t size);
        static void operator delete(void* memory);

        ~OpenglColorFrameBuffer() override;

        void Bind() override;
        void Unbind() override;

        IFrameTextureAttachment* GetFrameTextureAttachment() override;
        FrameBufferID GetFrameBufferId() const override;
        ViewPortSize GetViewPortSize() override;

    private:
        OpenglColorFrameBuffer(unsigned int width, unsigned int height);

    private:
        GLuint mFbo{0};
        GLuint mTexture{0};
        GLuint mRbo{0};
        unsigned int mWidth{0};
        unsigned int mHeight{0};
        OpenglFrameTextureAttachment* mAttachment{nullptr};

        friend class OpenglFrameBufferManager; // Only the manager creates framebuffers
    };

    class OpenglDepthFrameBuffer : public IFrameBuffer
    {
    public:
        // The object lives in the OpenglFrameBufferManager's MemoryChunkManager of this type,
        // so `delete` (also through the interface pointer) gives the block back to it.
        static void* operator new(size_t size);
        static void operator delete(void* memory);

        ~OpenglDepthFrameBuffer() override;

        void Bind() override;
        void Unbind() override;

        IFrameTextureAttachment* GetFrameTextureAttachment() override;
        FrameBufferID GetFrameBufferId() const override;
        ViewPortSize GetViewPortSize() override;

    private:
        OpenglDepthFrameBuffer(unsigned int width, unsigned int height);

    private:
        GLuint mFbo{0};
        GLuint mDepthTexture{0};
        GLuint mStencilRbo{0};
        unsigned int mWidth{0};
        unsigned int mHeight{0};
        OpenglFrameTextureAttachment* mAttachment{nullptr};

        friend class OpenglFrameBufferManager; // Only the manager creates framebuffers
    };
}
