#pragma once
#include <pch.h>
#include <Systems/Renderer/Resource/IFrameBuffer.hpp>

namespace CoreEngine
{
    class CORE_API IFrameBufferManager
    {
    public:
        virtual ~IFrameBufferManager() = default;
        virtual IFrameBuffer* GetFrameBuffer(FrameBufferID frameBufferId) = 0;
    };
}