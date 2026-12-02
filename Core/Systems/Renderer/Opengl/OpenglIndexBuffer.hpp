#pragma once
#include <iostream>
#include <glad/glad.h>
#include <Systems/Renderer/Resource/IIndexBuffer.hpp>

namespace CoreEngine
{
    class OpenglIndexBuffer : public IIndexBuffer
    {
    public:
        // The object lives in the OpenglResourceManager's MemoryChunkManager of this type,
        // so `delete` (also through the interface pointer) gives the block back to it.
        static void* operator new(size_t size);
        static void operator delete(void* memory);

        ~OpenglIndexBuffer();

        void SetData(
            unsigned int* data,
            unsigned int size,
            IndexBufferRenderMode renderMode = IndexBufferRenderMode::Static) override;

        void Bind() override;
        void UnBind() override;

        IndexBufferID GetIndexBufferId() const override;

    private:
        OpenglIndexBuffer(GLuint mEboId);

    private:
        GLuint mEboId;

    public:
        static OpenglIndexBuffer* Create();
    };
}
