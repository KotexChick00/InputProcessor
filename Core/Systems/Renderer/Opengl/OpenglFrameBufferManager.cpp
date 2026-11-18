#include <Systems/Renderer/Opengl/OpenglFrameBufferManager.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameBuffer.hpp>
#include <Logger/Logger.hpp>
#include <new>

namespace CoreEngine
{
    OpenglFrameBufferManager::OpenglFrameBufferManager()
        : mColorFrameBufferMemory(CreateFrameBufferMemoryConfig<OpenglColorFrameBuffer>())
        , mDepthFrameBufferMemory(CreateFrameBufferMemoryConfig<OpenglDepthFrameBuffer>())
        , mAttachmentMemory(CreateFrameBufferMemoryConfig<OpenglFrameTextureAttachment>())
    {
    }

    // --- Framebuffer memory ---

    void* OpenglFrameBufferManager::AllocateFrom(MemoryChunkManager& memoryChunkManager, size_t size, size_t blockSize, const char* typeName)
    {
        CORE_ASSERT(size <= blockSize && "Framebuffer object is bigger than the blocks of its MemoryChunkManager!");
        void* memory = memoryChunkManager.Allocate();
        if (memory == nullptr)
        {
            IP_ENGINE_ERROR("OpenglFrameBufferManager: no memory left for {}", typeName);
            throw std::bad_alloc();
        }
        return memory;
    }

    void OpenglFrameBufferManager::FreeTo(MemoryChunkManager OpenglFrameBufferManager::* memoryChunkManager, void* memory, const char* typeName)
    {
        if (memory == nullptr)
        {
            return;
        }
        if (sInstance == nullptr)
        {
            IP_ENGINE_ERROR("OpenglFrameBufferManager: {} deleted after the manager was freed, its memory is already released", typeName);
            return;
        }
        (sInstance->*memoryChunkManager).Free(memory);
    }

    void* OpenglFrameBufferManager::AllocateColorFrameBufferMemory(size_t size)
    {
        return AllocateFrom(GetInstance()->mColorFrameBufferMemory, size, sizeof(OpenglColorFrameBuffer), "OpenglColorFrameBuffer");
    }

    void OpenglFrameBufferManager::FreeColorFrameBufferMemory(void* memory)
    {
        FreeTo(&OpenglFrameBufferManager::mColorFrameBufferMemory, memory, "OpenglColorFrameBuffer");
    }

    void* OpenglFrameBufferManager::AllocateDepthFrameBufferMemory(size_t size)
    {
        return AllocateFrom(GetInstance()->mDepthFrameBufferMemory, size, sizeof(OpenglDepthFrameBuffer), "OpenglDepthFrameBuffer");
    }

    void OpenglFrameBufferManager::FreeDepthFrameBufferMemory(void* memory)
    {
        FreeTo(&OpenglFrameBufferManager::mDepthFrameBufferMemory, memory, "OpenglDepthFrameBuffer");
    }

    void* OpenglFrameBufferManager::AllocateAttachmentMemory(size_t size)
    {
        return AllocateFrom(GetInstance()->mAttachmentMemory, size, sizeof(OpenglFrameTextureAttachment), "OpenglFrameTextureAttachment");
    }

    void OpenglFrameBufferManager::FreeAttachmentMemory(void* memory)
    {
        FreeTo(&OpenglFrameBufferManager::mAttachmentMemory, memory, "OpenglFrameTextureAttachment");
    }

    IFrameBuffer* OpenglFrameBufferManager::GetFrameBuffer(FrameBufferID id)
    {
        auto it = mBuffers.find(id);
        if (it == mBuffers.end()) return nullptr;
        return it->second;
    }

    IFrameBuffer* OpenglFrameBufferManager::CreateColorFrameBuffer(unsigned int width, unsigned int height)
    {
        OpenglColorFrameBuffer* frameBuffer = new OpenglColorFrameBuffer(width, height);
        InsertFrameBuffer(frameBuffer);
        return frameBuffer;
    }

    IFrameBuffer* OpenglFrameBufferManager::CreateDepthFrameBuffer(unsigned int width, unsigned int height)
    {
        OpenglDepthFrameBuffer* frameBuffer = new OpenglDepthFrameBuffer(width, height);
        InsertFrameBuffer(frameBuffer);
        return frameBuffer;
    }

    OpenglFrameBufferManager::~OpenglFrameBufferManager()
    {
        isOnFree = true;

        for (auto pair : mBuffers)
        {
            delete pair.second;
        }
    }

    OpenglFrameBufferManager* OpenglFrameBufferManager::GetInstance()
    {
        if (sInstance == nullptr)
        {
            sInstance = new OpenglFrameBufferManager();
        }

        return sInstance;
    }

    void OpenglFrameBufferManager::InsertFrameBuffer(IFrameBuffer* frameBuffer)
    {
        if (mBuffers.contains(frameBuffer->GetFrameBufferId()))
        {
            IP_ENGINE_WARN("Framebuffer id {} existed, do nothing", frameBuffer->GetFrameBufferId());
            return;
        }

        mBuffers.insert({frameBuffer->GetFrameBufferId(), frameBuffer});
    }

    void OpenglFrameBufferManager::DeleteFrameBuffer(FrameBufferID frameBufferId)
    {
        if (isOnFree) return;

        if (mBuffers.contains(frameBufferId))
        {
            mBuffers.erase(frameBufferId);
        }
    }

    void OpenglFrameBufferManager::Free()
    {
        if (sInstance != nullptr)
        {
            delete sInstance;
            sInstance = nullptr;
        }
    }
}
