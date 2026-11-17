#pragma once
#include <Systems/Renderer/Resource/IResourceManager.hpp>
#include <Systems/Renderer/Opengl/OpenglVertexBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglIndexBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglShader.hpp>
#include <Systems/Renderer/Opengl/OpenglTexture.hpp>
#include <Systems/Renderer/Opengl/OpenglCubeMap.hpp>
#include <Systems/Renderer/Opengl/OpenglUniformBuffer.hpp>
#include <Systems/Renderer/Opengl/OpenglFrameBuffer.hpp>
#include <unordered_map>
#include <vector>

namespace CoreEngine
{
    class OpenglResourceManager : public IResourceManager
    {
    protected:
        OpenglResourceManager() = default;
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
        ITexture* CreateTexture(const std::string& file) override;
        ITexture* CreateTextureFromMemory(const unsigned char* data, unsigned int size) override;
        ICubeMap* CreateCubeMap(const CubemapTextureFiles& textureFiles) override;
        IUniformBuffer* CreateUniformBuffer() override;
        IFrameBuffer* CreateColorFrameBuffer(unsigned int width, unsigned int height) override;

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
        std::unordered_map<VertexBufferID, OpenglVertexBuffer*> mVertexBuffers;
        std::unordered_map<IndexBufferID, OpenglIndexBuffer*> mIndexBuffers;
        std::unordered_map<ShaderID, OpenglShader*> mShaders;
        std::unordered_map<TextureID, OpenglTexture*> mTextures;
        std::unordered_map<CubeMapID, OpenglCubeMap*> mCubeMaps;
        std::unordered_map<UniformBufferID, OpenglUniformBuffer*> mUniformBuffers;

        ///
        std::unordered_map<std::string, TextureID> mTexturePathCache;
        ///

        bool isOnFree = false;

    private:
        inline static OpenglResourceManager* sInstance = nullptr;
    };
}
