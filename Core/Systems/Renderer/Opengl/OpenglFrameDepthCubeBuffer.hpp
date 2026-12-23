#pragma once
#include <Systems/Renderer/Resource/IFrameDepthCubeBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameTextureAttachment.hpp>
#include <glad/glad.h>

namespace CoreEngine
{
    // Opengl framebuffer rendering into one face of a DEPTH_COMPONENT24 cubemap array at a time, no color output.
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
        void BindFace(unsigned int cube, unsigned int face) override;
        unsigned int GetCubeCount() const override;

        ViewPortSize GetViewPortSize() const override;
        FrameBufferID GetFrameBufferId() const override;
        // False when Opengl could not create it (e.g. no memory left): the OpenglFrameBufferManager frees it then.
        CORE_FORCE_INLINE bool IsComplete() const { return mIsComplete; }

        IFrameTextureAttachment* GetDepthAttachment() override;

    private:
        OpenglFrameDepthCubeBuffer(unsigned int size, unsigned int cubeCount);

    private:
        GLuint mFbo{0};
        GLuint mDepthCubeMaps{0};
        unsigned int mSize{0};
        unsigned int mCubeCount{0};
        bool mIsComplete{false};
        Unique<OpenglFrameTextureAttachment> mAttachment;

        friend class OpenglFrameBufferManager; // Only the manager creates framebuffers
    };
}
