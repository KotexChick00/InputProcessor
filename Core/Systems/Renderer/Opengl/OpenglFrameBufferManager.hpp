#pragma once

#include <unordered_map>
#include <memory>
#include <Systems/Renderer/Resource/IFrameBuffer.hpp>
#include <Systems/Renderer/Resource/IFrameBufferManager.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameBuffer.hpp>

namespace CoreEngine
{
    class OpenglFrameBufferManager : public IFrameBufferManager
    {
    public:
        static OpenglFrameBufferManager* GetInstance();
        IFrameBuffer* GetFrameBuffer(FrameBufferID frameBufferId) override;

        void InsertFrameBuffer(IFrameBuffer* frameBuffer);
        void DeleteFrameBuffer(FrameBufferID frameBufferId);

        static void Free();

    private:
        OpenglFrameBufferManager() = default;
        ~OpenglFrameBufferManager();

        std::unordered_map<FrameBufferID, IFrameBuffer*> mBuffers;
        bool isOnFree = false;

        inline static OpenglFrameBufferManager* sInstance = nullptr;
    };
}
