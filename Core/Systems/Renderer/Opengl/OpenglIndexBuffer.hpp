#pragma once
#include <iostream>
#include <glad/glad.h>
#include <Systems/Renderer/Resource/IIndexBuffer.hpp>

namespace CoreEngine
{
    class OpenglIndexBuffer : public IIndexBuffer
    {
    public:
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
