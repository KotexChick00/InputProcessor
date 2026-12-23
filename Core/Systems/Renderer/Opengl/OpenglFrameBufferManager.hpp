#pragma once

#include <unordered_map>
#include <memory>
#include <Systems/Renderer/Resource/IFrameBuffer.hpp>
#include <Systems/Renderer/Resource/BaseFrameBufferManager.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameColorBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameDepthBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameDepthCubeBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameMultisampleBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameTextureAttachment.hpp>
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
        IFrameColorBuffer* CreateColorFrameBuffer(unsigned int width, unsigned int height) override;
        IFrameDepthBuffer* CreateDepthFrameBuffer(unsigned int width, unsigned int height, bool withStencil = false) override;
        IFrameDepthCubeBuffer* CreateDepthCubeFrameBuffer(unsigned int size, unsigned int cubeCount) override;

        IFrameMultisampleBuffer* CreateMultisampleFrameBuffer(
            unsigned int width, unsigned int height, unsigned int sampleCount
        ) override;

        void InsertFrameBuffer(IFrameBuffer* frameBuffer);
        void DeleteFrameBuffer(FrameBufferID frameBufferId);

        static void Free();

        // Memory of the framebuffer objects, used by their operator new/delete.
        // Allocate*Memory: a block from the MemoryChunkManager of that type, throws std::bad_alloc when it is full.
        // Free*Memory: gives the block back. The manager must still be alive: framebuffers are deleted
        // before (or by) OpenglFrameBufferManager::Free().
        static void* AllocateFrameColorBufferMemory(size_t size);
        static void FreeFrameColorBufferMemory(void* memory);

        static void* AllocateFrameDepthBufferMemory(size_t size);
        static void FreeFrameDepthBufferMemory(void* memory);

        static void* AllocateFrameDepthCubeBufferMemory(size_t size);
        static void FreeFrameDepthCubeBufferMemory(void* memory);

        static void* AllocateFrameMultisampleBufferMemory(size_t size);
        static void FreeFrameMultisampleBufferMemory(void* memory);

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

        // Registers the new framebuffer and returns it, or frees it and returns null when Opengl could not create it.
        template <typename T>
        T* InsertIfComplete(T* frameBuffer);

        // Shared by the Allocate*Memory / Free*Memory functions.
        static void* AllocateFrom(MemoryChunkManager& memoryChunkManager, size_t size, size_t blockSize, const char* typeName);
        static void FreeTo(MemoryChunkManager OpenglFrameBufferManager::* memoryChunkManager, void* memory, const char* typeName);

    private:
        // Declared first so they are destroyed last: the destructor deletes the framebuffers into them.
        MemoryChunkManager mFrameColorBufferMemory;
        MemoryChunkManager mFrameDepthBufferMemory;
        MemoryChunkManager mFrameDepthCubeBufferMemory;
        MemoryChunkManager mFrameMultisampleBufferMemory;
        MemoryChunkManager mAttachmentMemory;

        std::unordered_map<FrameBufferID, IFrameBuffer*> mBuffers;
        bool mIsOnFree = false;

        inline static OpenglFrameBufferManager* sInstance = nullptr;
    };
}
