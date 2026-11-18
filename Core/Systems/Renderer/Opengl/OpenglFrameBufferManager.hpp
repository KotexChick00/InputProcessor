#pragma once

#include <unordered_map>
#include <memory>
#include <Systems/Renderer/Resource/IFrameBuffer.hpp>
#include <Systems/Renderer/Resource/BaseFrameBufferManager.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameBuffer.hpp>
#include <Memory/MemoryChunkManager.hpp>

namespace CoreEngine
{
    // Sizing of the MemoryChunkManager of each framebuffer type (framebuffers are few).
    constexpr size_t FRAMEBUFFER_COUNT_PER_CHUNK = 16;
    constexpr size_t MAX_FRAMEBUFFER_CHUNK_COUNT = 16;
    // Stack space reserved per MemoryChunk object (the object itself is ~100 bytes on x64).
    constexpr size_t FRAMEBUFFER_CHUNK_STACK_SIZE = 256;

    // Owns the Opengl framebuffers. Their objects (and their texture attachments) are allocated from
    // one MemoryChunkManager per type (the classes route operator new/delete to Allocate*Memory/Free*Memory).
    class OpenglFrameBufferManager : public BaseFrameBufferManager
    {
    public:
        static OpenglFrameBufferManager* GetInstance();
        IFrameBuffer* GetFrameBuffer(FrameBufferID frameBufferId) override;
        IFrameBuffer* CreateColorFrameBuffer(unsigned int width, unsigned int height) override;
        IFrameBuffer* CreateDepthFrameBuffer(unsigned int width, unsigned int height) override;

        void InsertFrameBuffer(IFrameBuffer* frameBuffer);
        void DeleteFrameBuffer(FrameBufferID frameBufferId);

        static void Free();

        // Memory of the framebuffer objects, used by their operator new/delete.
        // Allocate*Memory: a block from the MemoryChunkManager of that type, throws std::bad_alloc when it is full.
        // Free*Memory: gives the block back. The manager must still be alive: framebuffers are deleted
        // before (or by) OpenglFrameBufferManager::Free().
        static void* AllocateColorFrameBufferMemory(size_t size);
        static void FreeColorFrameBufferMemory(void* memory);

        static void* AllocateDepthFrameBufferMemory(size_t size);
        static void FreeDepthFrameBufferMemory(void* memory);

        static void* AllocateAttachmentMemory(size_t size);
        static void FreeAttachmentMemory(void* memory);

    private:
        OpenglFrameBufferManager();
        ~OpenglFrameBufferManager();

        template <typename T>
        static MemoryChunkManagerConfiguration CreateFrameBufferMemoryConfig()
        {
            MemoryChunkManagerConfiguration config;
            config.BlockSize = sizeof(T);
            config.BlockAlignment = static_cast<uint8_t>(alignof(T));
            config.MaxBlockCountPerChunk = FRAMEBUFFER_COUNT_PER_CHUNK;
            config.StackAllocateSize = MAX_FRAMEBUFFER_CHUNK_COUNT * FRAMEBUFFER_CHUNK_STACK_SIZE;
            return config;
        }

        // Shared by the Allocate*Memory / Free*Memory functions.
        static void* AllocateFrom(MemoryChunkManager& memoryChunkManager, size_t size, size_t blockSize, const char* typeName);
        static void FreeTo(MemoryChunkManager OpenglFrameBufferManager::* memoryChunkManager, void* memory, const char* typeName);

    private:
        // Declared first so they are destroyed last: the destructor deletes the framebuffers into them.
        MemoryChunkManager mColorFrameBufferMemory;
        MemoryChunkManager mDepthFrameBufferMemory;
        MemoryChunkManager mAttachmentMemory;

        std::unordered_map<FrameBufferID, IFrameBuffer*> mBuffers;
        bool isOnFree = false;

        inline static OpenglFrameBufferManager* sInstance = nullptr;
    };
}
