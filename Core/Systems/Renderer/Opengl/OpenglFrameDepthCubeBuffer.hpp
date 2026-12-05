#pragma once
#include <Systems/Renderer/Resource/IFrameDepthCubeBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameTextureAttachment.hpp>
#include <glad/glad.h>

namespace CoreEngine
{
    // Opengl framebuffer rendering into one face of a DEPTH_COMPONENT24 cubemap at a time, no color output.
    class OpenglFrameDepthCubeBuffer : public IFrameDepthCubeBuffer
    {
    public:
        // The object lives in the OpenglFrameBufferManager's MemoryChunkManager of this type,
        // so `delete` (also through the interface pointer) gives the block back to it.
        static void* operator new(size_t size);
        static void operator delete(void* memory);

        ~OpenglFrameDepthCubeBuffer() override;

        void Bind() override;
        void Unbind() override;
        void BindFace(unsigned int face) override;

        ViewPortSize GetViewPortSize() const override;
        FrameBufferID GetFrameBufferId() const override;

        IFrameTextureAttachment* GetDepthAttachment() override;

    private:
        explicit OpenglFrameDepthCubeBuffer(unsigned int size);

    private:
        GLuint mFbo{0};
        GLuint mDepthCubeMap{0};
        unsigned int mSize{0};
        OpenglFrameTextureAttachment* mAttachment{nullptr};

        friend class OpenglFrameBufferManager; // Only the manager creates framebuffers
    };
}
