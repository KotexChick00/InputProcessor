#include <Systems/Renderer/Opengl/OpenglResourceManager.hpp>
#include <Systems/Renderer/Resource/CubeMapLayout/CubeMapLayoutChain.hpp>
#include <Systems/Renderer/Resource/CubeMapLayout/EquirectangularLayoutHandler.hpp>
#include <Systems/Renderer/Opengl/OpenglDefaultShaders.hpp>
#include <Logger/Logger.hpp>
#include <stb_image.h>
#include <string>
#include <fstream>
#include <new>

namespace CoreEngine
{

    OpenglResourceManager::OpenglResourceManager()
        : mVertexBufferMemory(CreateResourceMemoryConfig<OpenglVertexBuffer>())
        , mIndexBufferMemory(CreateResourceMemoryConfig<OpenglIndexBuffer>())
        , mShaderMemory(CreateResourceMemoryConfig<OpenglShader>())
        , mTextureMemory(CreateResourceMemoryConfig<OpenglTexture>())
        , mCubeMapMemory(CreateResourceMemoryConfig<OpenglCubeMap>())
        , mUniformBufferMemory(CreateResourceMemoryConfig<OpenglUniformBuffer>())
    {
    }

    // --- Resource memory ---

    void* OpenglResourceManager::AllocateFrom(MemoryChunkManager& memoryChunkManager, size_t size, size_t blockSize, const char* resourceName)
    {
        CORE_ASSERT(size <= blockSize && "Resource object is bigger than the blocks of its MemoryChunkManager!");
        void* memory = memoryChunkManager.Allocate();
        if (memory == nullptr)
        {
            IP_ENGINE_ERROR("OpenglResourceManager: no memory left for {}", resourceName);
            throw std::bad_alloc();
        }
        return memory;
    }

    void OpenglResourceManager::FreeTo(MemoryChunkManager OpenglResourceManager::* memoryChunkManager, void* memory, const char* resourceName)
    {
        if (memory == nullptr)
        {
            return;
        }
        if (sInstance == nullptr)
        {
            IP_ENGINE_ERROR("OpenglResourceManager: {} deleted after the manager was freed, its memory is already released", resourceName);
            return;
        }
        (sInstance->*memoryChunkManager).Free(memory);
    }

    void* OpenglResourceManager::AllocateVertexBufferMemory(size_t size)
    {
        return AllocateFrom(GetInstance()->mVertexBufferMemory, size, sizeof(OpenglVertexBuffer), "OpenglVertexBuffer");
    }

    void OpenglResourceManager::FreeVertexBufferMemory(void* memory)
    {
        FreeTo(&OpenglResourceManager::mVertexBufferMemory, memory, "OpenglVertexBuffer");
    }

    void* OpenglResourceManager::AllocateIndexBufferMemory(size_t size)
    {
        return AllocateFrom(GetInstance()->mIndexBufferMemory, size, sizeof(OpenglIndexBuffer), "OpenglIndexBuffer");
    }

    void OpenglResourceManager::FreeIndexBufferMemory(void* memory)
    {
        FreeTo(&OpenglResourceManager::mIndexBufferMemory, memory, "OpenglIndexBuffer");
    }

    void* OpenglResourceManager::AllocateShaderMemory(size_t size)
    {
        return AllocateFrom(GetInstance()->mShaderMemory, size, sizeof(OpenglShader), "OpenglShader");
    }

    void OpenglResourceManager::FreeShaderMemory(void* memory)
    {
        FreeTo(&OpenglResourceManager::mShaderMemory, memory, "OpenglShader");
    }

    void* OpenglResourceManager::AllocateTextureMemory(size_t size)
    {
        return AllocateFrom(GetInstance()->mTextureMemory, size, sizeof(OpenglTexture), "OpenglTexture");
    }

    void OpenglResourceManager::FreeTextureMemory(void* memory)
    {
        FreeTo(&OpenglResourceManager::mTextureMemory, memory, "OpenglTexture");
    }

    void* OpenglResourceManager::AllocateCubeMapMemory(size_t size)
    {
        return AllocateFrom(GetInstance()->mCubeMapMemory, size, sizeof(OpenglCubeMap), "OpenglCubeMap");
    }

    void OpenglResourceManager::FreeCubeMapMemory(void* memory)
    {
        FreeTo(&OpenglResourceManager::mCubeMapMemory, memory, "OpenglCubeMap");
    }

    void* OpenglResourceManager::AllocateUniformBufferMemory(size_t size)
    {
        return AllocateFrom(GetInstance()->mUniformBufferMemory, size, sizeof(OpenglUniformBuffer), "OpenglUniformBuffer");
    }

    void OpenglResourceManager::FreeUniformBufferMemory(void* memory)
    {
        FreeTo(&OpenglResourceManager::mUniformBufferMemory, memory, "OpenglUniformBuffer");
    }

    OpenglResourceManager::~OpenglResourceManager()
    {
        isOnFree = true;

        for (auto kv : mVertexBuffers)
        {
            delete kv.second;
        }

        for (auto kv : mIndexBuffers)
        {
            delete kv.second;
        }

        for (auto kv : mShaders)
        {
            delete kv.second;
        }

        for (auto kv : mTextures)
        {
            delete kv.second;
        }

        for (auto kv : mCubeMaps)
        {
            delete kv.second;
        }
        for (auto kv : mUniformBuffers)
        {
            delete kv.second;
        }
    }

    IVertexBuffer* OpenglResourceManager::GetVertexBuffer(VertexBufferID vertexBufferId)
    {
        if (mVertexBuffers.contains(vertexBufferId))
        {
            return mVertexBuffers.at(vertexBufferId);
        }

        IP_ENGINE_WARN("OpenglResourceManager not found vertex buffer with id {}, return null", vertexBufferId);
        return nullptr;
    }

    IUniformBuffer* OpenglResourceManager::GetUniformBuffer(UniformBufferID uniformBufferId)
    {
        if (mUniformBuffers.contains(uniformBufferId))
        {
            return mUniformBuffers.at(uniformBufferId);
        }

        IP_ENGINE_WARN("OpenglResourceManager not found uniform buffer with id {}, return null", uniformBufferId);
        return nullptr;
    }

    IVertexBuffer* OpenglResourceManager::CreateVertexBuffer()
    {
        return OpenglVertexBuffer::Create();
    }

    IIndexBuffer* OpenglResourceManager::CreateIndexBuffer()
    {
        return OpenglIndexBuffer::Create();
    }

    IShader* OpenglResourceManager::CreateShaderFromSources(const std::string& vertexSource, const std::string& fragmentSource)
    {
        auto* shader = OpenglShader::FromSource(vertexSource, fragmentSource);
        InsertShader(shader);
        return shader;
    }

    IShader* OpenglResourceManager::CreateShaderFromFiles(const std::string& vertexFile, const std::string& fragmentFile)
    {
        auto* shader = OpenglShader::FromFiles(vertexFile, fragmentFile);
        InsertShader(shader);
        return shader;
    }

    ITexture* OpenglResourceManager::CreateTexture(
        const std::string& file, TextureColorSpace colorSpace, const TextureConfiguration& sampler
    )
    {
        auto it = mTexturePathCache.find({file, colorSpace, sampler});
        if (it != mTexturePathCache.end())
        {
            return GetTexture(it->second);
        }

        OpenglTexture* texture = OpenglTexture::FromFile(file, colorSpace, sampler);

        if (texture != nullptr)
        {
            mTexturePathCache[{file, colorSpace, sampler}] = texture->GetTextureId();
        }

        return texture; // ham nay da bi sua
    }

    ITexture* OpenglResourceManager::CreateTextureFromMemory(
        const unsigned char* data, unsigned int size, TextureColorSpace colorSpace, const TextureConfiguration& sampler
    )
    {
        return OpenglTexture::FromMemory(data, size, colorSpace, sampler);
    }

    ICubeMap* OpenglResourceManager::CreateCubeMap(const CubemapTextureFiles& textureFiles)
    {
        CubeMapFiles cubemapFiles;
        cubemapFiles.Front = textureFiles.Front;
        cubemapFiles.Back = textureFiles.Back;
        cubemapFiles.Bottom = textureFiles.Bot;
        cubemapFiles.Top = textureFiles.Top;
        cubemapFiles.Left = textureFiles.Left;
        cubemapFiles.Right = textureFiles.Right;

        return OpenglCubeMap::FromFiles(cubemapFiles);
    }

    ICubeMap* OpenglResourceManager::CreateCubeMapFromFile(const std::string& file)
    {
        stbi_set_flip_vertically_on_load(false); // Cubemap faces keep their rows from the top
        int width = 0;
        int height = 0;
        int channels = 0;
        // An HDR image keeps its range: only the panorama layout
        if (stbi_is_hdr(file.c_str()) != 0)
        {
            float* radiance = stbi_loadf(file.c_str(), &width, &height, &channels, 3);
            if (radiance == nullptr)
            {
                IP_ENGINE_ERROR("OpenglResourceManager: failed to load the cubemap image '{}'", file);
                return nullptr;
            }
            const CubeMapHdrFaces faces = EquirectangularLayoutHandler::CreateHdrFaces(radiance, width, height);
            stbi_image_free(radiance);
            if (!faces.IsValid())
            {
                IP_ENGINE_ERROR("OpenglResourceManager: '{}' ({}x{}) isn't a 2:1 panorama", file, width, height);
                return nullptr;
            }
            return CreateCubeMapFromHdrFaces(faces);
        }

        unsigned char* pixels = stbi_load(file.c_str(), &width, &height, &channels, 0);
        if (pixels == nullptr)
        {
            IP_ENGINE_ERROR("OpenglResourceManager: failed to load the cubemap image '{}'", file);
            return nullptr;
        }

        if (mCubeMapLayoutChain == nullptr)
        {
            mCubeMapLayoutChain = CubeMapLayoutChain::CreateDefault();
        }

        CubeMapSourceImage image;
        image.Pixels = pixels;
        image.Width = width;
        image.Height = height;
        image.Channels = channels;
        ICubeMap* cubeMap = mCubeMapLayoutChain->Handle(image, *this);
        stbi_image_free(pixels);

        if (cubeMap == nullptr)
        {
            IP_ENGINE_ERROR("OpenglResourceManager: '{}' ({}x{}) isn't a cubemap layout (horizontal cross 4:3, vertical cross 3:4 or panorama 2:1)", file, width, height);
        }
        return cubeMap;
    }

    ICubeMap* OpenglResourceManager::CreateCubeMapFromFaces(const CubeMapFaceImages& faces)
    {
        return OpenglCubeMap::FromFaces(faces);
    }

    ICubeMap* OpenglResourceManager::CreateCubeMapFromHdrFaces(const CubeMapHdrFaces& faces)
    {
        return OpenglCubeMap::FromHdrFaces(faces);
    }

    ICubeMap* OpenglResourceManager::CreatePrefilteredCubeMap(ICubeMap& source)
    {
        if (mEnvironmentFilterShader == nullptr)
        {
            mEnvironmentFilterShader = CreateShaderFromSources(
                DEFAULT_ENVIRONMENT_FILTER_VERTEX_SHADER, DEFAULT_ENVIRONMENT_FILTER_FRAGMENT_SHADER
            );
        }
        if (mEnvironmentFilterShader == nullptr)
        {
            return nullptr;
        }
        return OpenglCubeMap::CreatePrefiltered(source, *mEnvironmentFilterShader);
    }

    ITexture* OpenglResourceManager::CreateFloatTexture(unsigned int width, unsigned int height, const float* rg)
    {
        return OpenglTexture::FromFloats(width, height, rg);
    }

    IUniformBuffer* OpenglResourceManager::CreateUniformBuffer()
    {
        return OpenglUniformBuffer::Create();
    }

    IIndexBuffer* OpenglResourceManager::GetIndexBuffer(IndexBufferID indexBufferId)
    {
        if (mIndexBuffers.contains(indexBufferId))
        {
            return mIndexBuffers.at(indexBufferId);
        }

        IP_ENGINE_WARN("OpenglResourceManager not found index buffer with id {}, return null", indexBufferId);
        return nullptr;
    }

    IShader* OpenglResourceManager::GetShader(ShaderID shaderId)
    {
        if (mShaders.contains(shaderId))
        {
            return mShaders.at(shaderId);
        }

        IP_ENGINE_WARN("OpenglResourceManager not found shader with id {}, return null", shaderId);
        return nullptr;
    }

    ITexture* OpenglResourceManager::GetTexture(TextureID textureId)
    {
        if (mTextures.contains(textureId))
        {
            return mTextures.at(textureId);
        }

        IP_ENGINE_WARN("OpenglResourceManager not found texture with id {}, return null", textureId);
        return nullptr;
    }

    ICubeMap* OpenglResourceManager::GetCubeMap(CubeMapID cubeMapId)
    {
        if (mCubeMaps.contains(cubeMapId))
        {
            return mCubeMaps.at(cubeMapId);
        }

        IP_ENGINE_WARN("OpenglResourceManager not found cube map with id {}, return null", cubeMapId);
        return nullptr;
    }

    void OpenglResourceManager::Free()
    {
        if (sInstance != nullptr)
        {
            delete sInstance;
            sInstance = nullptr;
        }
    }

    void OpenglResourceManager::InsertVertexBuffer(OpenglVertexBuffer* vertexBuffer)
    {
        if (vertexBuffer == nullptr) return;
        VertexBufferID id = vertexBuffer->GetVertexBufferId();
        if (mVertexBuffers.contains(id))
        {
            IP_ENGINE_WARN("OpenglResourceManager vertex buffer with id {} already exists, skipping insert", id);
            return;
        }
        mVertexBuffers.insert({id, vertexBuffer});
    }

    void OpenglResourceManager::InsertIndexBuffer(OpenglIndexBuffer* openglIndexBuffer)
    {
        if (openglIndexBuffer == nullptr) return;
        IndexBufferID id = openglIndexBuffer->GetIndexBufferId();
        if (mIndexBuffers.contains(id))
        {
            IP_ENGINE_WARN("OpenglResourceManager index buffer with id {} already exists, skipping insert", id);
            return;
        }
        mIndexBuffers.insert({id, openglIndexBuffer});
    }

    void OpenglResourceManager::InsertShader(OpenglShader* shader)
    {
        if (shader == nullptr) return;
        ShaderID id = shader->GetShaderId();
        if (mShaders.contains(id))
        {
            IP_ENGINE_WARN("OpenglResourceManager shader with id {} already exists, skipping insert", id);
            return;
        }
        mShaders.insert({id, shader});
    }

    void OpenglResourceManager::InsertTexture(OpenglTexture* texture)
    {
        if (texture == nullptr) return;
        TextureID id = texture->GetTextureId();
        if (mTextures.contains(id))
        {
            IP_ENGINE_WARN("OpenglResourceManager texture with id {} already exists, skipping insert", id);
            return;
        }
        mTextures.insert({id, texture});
    }

    void OpenglResourceManager::InsertCubeMap(OpenglCubeMap* cubeMap)
    {
        if (cubeMap == nullptr) return;
        CubeMapID id = cubeMap->GetCubeMapId();
        if (mCubeMaps.contains(id))
        {
            IP_ENGINE_WARN("OpenglResourceManager cubemap with id {} already exists, skipping insert", id);
            return;
        }
        mCubeMaps.insert({id, cubeMap});
    }

    void OpenglResourceManager::InsertUniformBuffer(OpenglUniformBuffer* uniformBuffer)
    {
        if (uniformBuffer == nullptr) return;
        UniformBufferID id = uniformBuffer->GetUniformId();
        if (mUniformBuffers.contains(id))
        {
            IP_ENGINE_WARN("OpenglResourceManager uniform buffer with id {} already exists, skipping insert", id);
            return;
        }
        mUniformBuffers.insert({id, uniformBuffer});
    }

    void OpenglResourceManager::RemoveUniformBuffer(UniformBufferID uniformBufferId)
    {
        if (isOnFree) return;
        if (mUniformBuffers.contains(uniformBufferId))
        {
            mUniformBuffers.erase(uniformBufferId);
            return;
        }
        IP_ENGINE_WARN("OpenglResourceManager cannot remove uniform buffer with id {} because it does not exist", uniformBufferId);
    }

    void OpenglResourceManager::RemoveVertexBuffer(VertexBufferID vertexBufferId)
    {
        if (isOnFree) return;
        if (mVertexBuffers.contains(vertexBufferId))
        {
            mVertexBuffers.erase(vertexBufferId);
            return;
        }
        IP_ENGINE_WARN("OpenglResourceManager cannot remove vertex buffer with id {} because it does not exist", vertexBufferId);
    }

    void OpenglResourceManager::RemoveIndexBuffer(IndexBufferID indexBufferId)
    {
        if (isOnFree) return;
        if (mIndexBuffers.contains(indexBufferId))
        {
            mIndexBuffers.erase(indexBufferId);
            return;
        }
        IP_ENGINE_WARN("OpenglResourceManager cannot remove index buffer with id {} because it does not exist", indexBufferId);
    }

    void OpenglResourceManager::RemoveShader(ShaderID shaderId)
    {
        if (isOnFree) return;
        if (mShaders.contains(shaderId))
        {
            mShaders.erase(shaderId);
            return;
        }
        IP_ENGINE_WARN("OpenglResourceManager cannot remove shader with id {} because it does not exist", shaderId);
    }

    void OpenglResourceManager::RemoveTexture(TextureID textureId)
    {
        if (isOnFree) return;
        if (mTextures.contains(textureId))
        {
            mTextures.erase(textureId);
            for (auto it = mTexturePathCache.begin(); it != mTexturePathCache.end();)
            {
                if (it->second == textureId)
                {
                    it = mTexturePathCache.erase(it);
                }
                else
                {
                    ++it;
                }
            }
            return;
        }
        IP_ENGINE_WARN("OpenglResourceManager cannot remove texture with id {} because it does not exist", textureId);
    }

    void OpenglResourceManager::RemoveCubeMap(CubeMapID cubeMapId)
    {
        if (isOnFree) return;
        if (mCubeMaps.contains(cubeMapId))
        {
            mCubeMaps.erase(cubeMapId);
            return;
        }
        IP_ENGINE_WARN("OpenglResourceManager cannot remove cubemap with id {} because it does not exist", cubeMapId);
    }
}
