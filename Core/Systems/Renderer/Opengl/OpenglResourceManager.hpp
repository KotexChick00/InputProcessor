#pragma once
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>
#include <Memory/MemoryChunkManager.hpp>
#include <Systems/Renderer/Opengl/OpenglVertexBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglIndexBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglShader.hpp>
#include <Systems/Renderer/Opengl/OpenglTexture.hpp>
#include <Systems/Renderer/Opengl/OpenglCubeMap.hpp>
#include <Systems/Renderer/Opengl/OpenglUniformBuffer.hpp>
#include <Systems/Renderer/Resource/CubeMapLayout/ICubeMapLayoutHandler.hpp>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace CoreEngine
{
    // Sizing of the MemoryChunkManager of each resource type.
    constexpr size_t RESOURCE_COUNT_PER_CHUNK = 64;
    constexpr size_t MAX_RESOURCE_CHUNK_COUNT = 64;
    // Stack space reserved per MemoryChunk object (the object itself is ~100 bytes on x64).
    constexpr size_t RESOURCE_CHUNK_STACK_SIZE = 256;

    // Owns the Opengl resources. Their objects are allocated from one MemoryChunkManager per
    // resource type (the resource classes route operator new/delete to AllocateResourceMemory/FreeResourceMemory).
    class OpenglResourceManager : public BaseResourceManager
    {
    protected:
        OpenglResourceManager();
        ~OpenglResourceManager();

    public:
        static OpenglResourceManager* GetInstance()
        {
            if (sInstance == nullptr)
            {
                sInstance = new OpenglResourceManager();
            }

            return sInstance;
        }

        static void Free();

        // Memory of the resource objects, used by their operator new/delete.
        // Allocate*Memory: a block from the MemoryChunkManager of that type, throws std::bad_alloc when it is full.
        // Free*Memory: gives the block back. The manager must still be alive: resources are deleted
        // before (or by) OpenglResourceManager::Free().
        static void* AllocateVertexBufferMemory(size_t size);
        static void FreeVertexBufferMemory(void* memory);

        static void* AllocateIndexBufferMemory(size_t size);
        static void FreeIndexBufferMemory(void* memory);

        static void* AllocateShaderMemory(size_t size);
        static void FreeShaderMemory(void* memory);

        static void* AllocateTextureMemory(size_t size);
        static void FreeTextureMemory(void* memory);

        static void* AllocateCubeMapMemory(size_t size);
        static void FreeCubeMapMemory(void* memory);

        static void* AllocateUniformBufferMemory(size_t size);
        static void FreeUniformBufferMemory(void* memory);

    public:
        IVertexBuffer* GetVertexBuffer(VertexBufferID vertexBufferId) override;
        IIndexBuffer* GetIndexBuffer(IndexBufferID indexBufferId) override;
        IShader* GetShader(ShaderID shaderId) override;
        ITexture* GetTexture(TextureID textureId) override;
        ICubeMap* GetCubeMap(CubeMapID cubeMapId) override;
        // Uniform buffer API
        IUniformBuffer* GetUniformBuffer(UniformBufferID uniformBufferId) override;

        IVertexBuffer* CreateVertexBuffer() override;
        IIndexBuffer* CreateIndexBuffer() override;
        IShader* CreateShaderFromSources(const std::string& vertexSource, const std::string& fragmentSource) override;
        IShader* CreateShaderFromFiles(const std::string& vertexFile, const std::string& fragmentFile) override;
        ITexture* CreateTexture(
            const std::string& file, TextureColorSpace colorSpace, const TextureConfiguration& sampler
        ) override;
        ITexture* CreateTextureFromMemory(
            const unsigned char* data,
            unsigned int size,
            TextureColorSpace colorSpace,
            const TextureConfiguration& sampler
        ) override;
        ICubeMap* CreateCubeMap(const CubemapTextureFiles& textureFiles) override;
        ICubeMap* CreateCubeMapFromFile(const std::string& file) override;
        ICubeMap* CreateCubeMapFromFaces(const CubeMapFaceImages& faces) override;
        ICubeMap* CreateCubeMapFromHdrFaces(const CubeMapHdrFaces& faces) override;
        ICubeMap* CreatePrefilteredCubeMap(ICubeMap& source) override;
        ITexture* CreateFloatTexture(unsigned int width, unsigned int height, const float* rg) override;
        IUniformBuffer* CreateUniformBuffer() override;

        void InsertVertexBuffer(OpenglVertexBuffer* vertexBuffer);
        void InsertIndexBuffer(OpenglIndexBuffer* openglIndexBuffer);
        void InsertShader(OpenglShader* shader);
        void InsertTexture(OpenglTexture* texture);
        void InsertCubeMap(OpenglCubeMap* cubeMap);
        void InsertUniformBuffer(OpenglUniformBuffer* uniformBuffer);

        void RemoveVertexBuffer(VertexBufferID vertexBufferId);
        void RemoveIndexBuffer(IndexBufferID indexBufferId);
        void RemoveShader(ShaderID shaderId);
        void RemoveTexture(TextureID textureId);
        void RemoveCubeMap(CubeMapID cubeMapId);
        void RemoveUniformBuffer(UniformBufferID uniformBufferId);

    private:
        template <typename T>
        static MemoryChunkManagerConfiguration CreateResourceMemoryConfig()
        {
            MemoryChunkManagerConfiguration config;
            config.BlockSize = sizeof(T);
            config.BlockAlignment = static_cast<uint8_t>(alignof(T));
            config.MaxBlockCountPerChunk = RESOURCE_COUNT_PER_CHUNK;
            config.StackAllocateSize = MAX_RESOURCE_CHUNK_COUNT * RESOURCE_CHUNK_STACK_SIZE;
            return config;
        }

        // Shared by the Allocate*Memory / Free*Memory functions.
        static void* AllocateFrom(MemoryChunkManager& memoryChunkManager, size_t size, size_t blockSize, const char* resourceName);
        static void FreeTo(MemoryChunkManager OpenglResourceManager::* memoryChunkManager, void* memory, const char* resourceName);

    private:
        // Declared first so they are destroyed last: the destructor deletes the resources into them.
        MemoryChunkManager mVertexBufferMemory;
        MemoryChunkManager mIndexBufferMemory;
        MemoryChunkManager mShaderMemory;
        MemoryChunkManager mTextureMemory;
        MemoryChunkManager mCubeMapMemory;
        MemoryChunkManager mUniformBufferMemory;

        std::unordered_map<VertexBufferID, OpenglVertexBuffer*> mVertexBuffers;
        std::unordered_map<IndexBufferID, OpenglIndexBuffer*> mIndexBuffers;
        std::unordered_map<ShaderID, OpenglShader*> mShaders;
        std::unordered_map<TextureID, OpenglTexture*> mTextures;
        std::unordered_map<CubeMapID, OpenglCubeMap*> mCubeMaps;
        std::unordered_map<UniformBufferID, OpenglUniformBuffer*> mUniformBuffers;

        ///
        // One texture per file, color space and sampler
        std::map<std::tuple<std::string, TextureColorSpace, TextureConfiguration>, TextureID> mTexturePathCache;
        ///

        Unique<ICubeMapLayoutHandler> mCubeMapLayoutChain; // CreateCubeMapFromFile, built on the first use
        IShader* mEnvironmentFilterShader = nullptr;       // CreatePrefilteredCubeMap, built on the first use

        bool isOnFree = false;

    private:
        inline static OpenglResourceManager* sInstance = nullptr;
    };
}
