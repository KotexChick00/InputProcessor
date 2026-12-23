#include <Systems/Renderer/Opengl/OpenglFrameBufferManager.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameColorBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameDepthBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameDepthCubeBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameMultisampleBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameTextureAttachment.hpp>
#include <Logger/Logger.hpp>
#include <new>

namespace CoreEngine
{
    OpenglFrameBufferManager::OpenglFrameBufferManager()
        : mFrameColorBufferMemory(CreateFrameBufferMemoryConfig<OpenglFrameColorBuffer>())
        , mFrameDepthBufferMemory(CreateFrameBufferMemoryConfig<OpenglFrameDepthBuffer>())
        , mFrameDepthCubeBufferMemory(CreateFrameBufferMemoryConfig<OpenglFrameDepthCubeBuffer>())
        , mFrameMultisampleBufferMemory(CreateFrameBufferMemoryConfig<OpenglFrameMultisampleBuffer>())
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

    void* OpenglFrameBufferManager::AllocateFrameColorBufferMemory(size_t size)
    {
        return AllocateFrom(GetInstance()->mFrameColorBufferMemory, size, sizeof(OpenglFrameColorBuffer), "OpenglFrameColorBuffer");
    }

    void OpenglFrameBufferManager::FreeFrameColorBufferMemory(void* memory)
    {
        FreeTo(&OpenglFrameBufferManager::mFrameColorBufferMemory, memory, "OpenglFrameColorBuffer");
    }

    void* OpenglFrameBufferManager::AllocateFrameDepthBufferMemory(size_t size)
    {
        return AllocateFrom(GetInstance()->mFrameDepthBufferMemory, size, sizeof(OpenglFrameDepthBuffer), "OpenglFrameDepthBuffer");
    }

    void OpenglFrameBufferManager::FreeFrameDepthBufferMemory(void* memory)
    {
        FreeTo(&OpenglFrameBufferManager::mFrameDepthBufferMemory, memory, "OpenglFrameDepthBuffer");
    }

    void* OpenglFrameBufferManager::AllocateFrameDepthCubeBufferMemory(size_t size)
    {
        return AllocateFrom(GetInstance()->mFrameDepthCubeBufferMemory, size, sizeof(OpenglFrameDepthCubeBuffer), "OpenglFrameDepthCubeBuffer");
    }

    void OpenglFrameBufferManager::FreeFrameDepthCubeBufferMemory(void* memory)
    {
        FreeTo(&OpenglFrameBufferManager::mFrameDepthCubeBufferMemory, memory, "OpenglFrameDepthCubeBuffer");
    }

    void* OpenglFrameBufferManager::AllocateFrameMultisampleBufferMemory(size_t size)
    {
        return AllocateFrom(
            GetInstance()->mFrameMultisampleBufferMemory,
            size,
            sizeof(OpenglFrameMultisampleBuffer),
            "OpenglFrameMultisampleBuffer"
        );
    }

    void OpenglFrameBufferManager::FreeFrameMultisampleBufferMemory(void* memory)
    {
        FreeTo(&OpenglFrameBufferManager::mFrameMultisampleBufferMemory, memory, "OpenglFrameMultisampleBuffer");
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
        return it != mBuffers.end() ? it->second : nullptr;
    }

    template <typename T>
    T* OpenglFrameBufferManager::InsertIfComplete(T* frameBuffer)
    {
        if (!frameBuffer->IsComplete())
        {
            delete frameBuffer;
            return nullptr;
        }
        InsertFrameBuffer(frameBuffer);
        return frameBuffer;
    }

    IFrameColorBuffer* OpenglFrameBufferManager::CreateColorFrameBuffer(unsigned int width, unsigned int height)
    {
        return InsertIfComplete(new OpenglFrameColorBuffer(width, height));
    }

    IFrameDepthBuffer* OpenglFrameBufferManager::CreateDepthFrameBuffer(unsigned int width, unsigned int height, bool withStencil)
    {
        return InsertIfComplete(new OpenglFrameDepthBuffer(width, height, withStencil));
    }

    IFrameDepthCubeBuffer* OpenglFrameBufferManager::CreateDepthCubeFrameBuffer(unsigned int size, unsigned int cubeCount)
    {
        return InsertIfComplete(new OpenglFrameDepthCubeBuffer(size, cubeCount));
    }

    IFrameMultisampleBuffer* OpenglFrameBufferManager::CreateMultisampleFrameBuffer(
        unsigned int width, unsigned int height, unsigned int sampleCount
    )
    {
        return InsertIfComplete(new OpenglFrameMultisampleBuffer(width, height, sampleCount));
    }

    OpenglFrameBufferManager::~OpenglFrameBufferManager()
    {
        mIsOnFree = true;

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
        if (mIsOnFree)
        {
            return;
        }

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
