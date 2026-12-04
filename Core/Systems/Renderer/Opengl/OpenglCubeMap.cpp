#include <Systems/Renderer/Opengl/OpenglCubeMap.hpp>
#include <Systems/Renderer/Opengl/OpenglResourceManager.hpp>
#include <Systems/Renderer/Opengl/OpenglConstantFactory.hpp>
#include <Logger/Logger.hpp>
#include <glad/glad.h>
#include <array>

#include <stb_image.h>

namespace CoreEngine
{

    // --- Constructor / Destructor ---
    OpenglCubeMap::OpenglCubeMap(GLuint cubemap)
        : mCubemapId(cubemap)
    {
    }

    OpenglCubeMap::~OpenglCubeMap()
    {
        if (mCubemapId != 0)
        {
            OpenglResourceManager::GetInstance()->RemoveCubeMap(GetCubeMapId());
            glDeleteTextures(1, &mCubemapId);
            mCubemapId = 0;
        }
    }

    void OpenglCubeMap::Config(const CubeMapConfiguration& configuration)
    {
        if (mCubemapId == 0)
        {
            IP_ENGINE_WARN("Cannot configure invalid cubemap (ID: 0)");
            return;
        }

        glBindTexture(GL_TEXTURE_CUBE_MAP, mCubemapId);

        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, OpenglConstantFactory::ToGLMinFilter(configuration.MinFilterMethod));
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, OpenglConstantFactory::ToGLMagFilter(configuration.MagFilterMethod));
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, OpenglConstantFactory::ToGLWrap(configuration.WrapSMethod));
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, OpenglConstantFactory::ToGLWrap(configuration.WrapTMethod));
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, OpenglConstantFactory::ToGLWrap(configuration.WrapRMethod));

        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    }

    void OpenglCubeMap::SetCubeMap(const std::string& samplerName, IShader* shader)
    {
        SetCubeMap(samplerName, 0, shader);
    }

    void OpenglCubeMap::SetCubeMap(const std::string& samplerName, unsigned int textureIdx, IShader* shader)
    {
        if (mCubemapId == 0)
        {
            IP_ENGINE_ERROR("Cannot bind invalid cubemap (ID: 0) to uniform '{}'", samplerName);
            return;
        }

        if (!shader)
        {
            IP_ENGINE_ERROR("Shader pointer is null when binding cubemap uniform '{}'", samplerName);
            return;
        }

        glActiveTexture(GL_TEXTURE0 + textureIdx);
        glBindTexture(GL_TEXTURE_CUBE_MAP, mCubemapId);

        shader->Use();
        shader->SetUniform1i(samplerName, static_cast<int>(textureIdx));
    }

    CubeMapID OpenglCubeMap::GetCubeMapId() const
    {
        return static_cast<CubeMapID>(mCubemapId);
    }

    OpenglCubeMap* OpenglCubeMap::FromFiles(CubeMapFiles cubemapFiles)
    {
        // Indexed by CubeMapFace: +X (right), -X (left), +Y (top), -Y (bottom), +Z (front), -Z (back)
        const std::array<const std::string*, CUBE_MAP_FACE_COUNT> files = {
            &cubemapFiles.Right, &cubemapFiles.Left, &cubemapFiles.Top, &cubemapFiles.Bottom, &cubemapFiles.Front, &cubemapFiles.Back};

        stbi_set_flip_vertically_on_load(false); // Cubemap faces keep their rows from the top

        CubeMapFaceImages faces;
        for (size_t faceIndex = 0; faceIndex < CUBE_MAP_FACE_COUNT; ++faceIndex)
        {
            const std::string& file = *files[faceIndex];
            int width = 0;
            int height = 0;
            int channels = 0;
            // Every face gets the channel count of the first one
            unsigned char* data = stbi_load(file.c_str(), &width, &height, &channels, faces.Channels);
            if (data == nullptr)
            {
                IP_ENGINE_ERROR("Failed to load cubemap face {} from path: '{}'", faceIndex, file);
                return nullptr;
            }
            if (faceIndex == 0)
            {
                faces.Size = width;
                faces.Channels = channels;
            }

            if (width != height || width != faces.Size)
            {
                IP_ENGINE_ERROR("Cubemap face '{}' is {}x{}: the faces must be square and of the same size ({}x{})", file, width, height, faces.Size, faces.Size);
                stbi_image_free(data);
                return nullptr;
            }

            faces.Faces[faceIndex].assign(data, data + static_cast<size_t>(width) * static_cast<size_t>(height) * static_cast<size_t>(faces.Channels));
            stbi_image_free(data);
        }

        return FromFaces(faces);
    }

    OpenglCubeMap* OpenglCubeMap::FromFaces(const CubeMapFaceImages& faces)
    {
        if (!faces.IsValid())
        {
            IP_ENGINE_ERROR("Cannot create a cubemap from invalid faces (size {}, {} channels)", faces.Size, faces.Channels);
            return nullptr;
        }

        GLenum internalFormat = GL_RGBA8;
        GLenum dataFormat = GL_RGBA;
        if (faces.Channels == 3)
        {
            internalFormat = GL_RGB8;
            dataFormat = GL_RGB;
        }
        else if (faces.Channels == 1)
        {
            internalFormat = GL_R8;
            dataFormat = GL_RED;
        }

        GLuint texId = 0;
        glGenTextures(1, &texId);
        glBindTexture(GL_TEXTURE_CUBE_MAP, texId);

        // Rows of 1 or 3 channel images aren't 4-byte aligned
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        for (size_t faceIndex = 0; faceIndex < CUBE_MAP_FACE_COUNT; ++faceIndex)
        {
            const GLenum target = GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(faceIndex);
            glTexImage2D(target, 0, internalFormat, faces.Size, faces.Size, 0, dataFormat, GL_UNSIGNED_BYTE, faces.Faces[faceIndex].data());
        }
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

        if (faces.Channels == 1)
        {
            // Grey, not red
            glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_SWIZZLE_G, GL_RED);
            glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_SWIZZLE_B, GL_RED);
        }

        // Sensible defaults; the min filter samples the mipmaps generated below
        CubeMapConfiguration defaultConfig;
        defaultConfig.MagFilterMethod = CubeMapMagFilterMethod::BiLinear;
        defaultConfig.MinFilterMethod = CubeMapMinFilterMethod::BiLinearMimapBiLinear;
        defaultConfig.WrapSMethod = CubeMapWrapMethod::ClampToEdge;
        defaultConfig.WrapTMethod = CubeMapWrapMethod::ClampToEdge;
        defaultConfig.WrapRMethod = CubeMapWrapMethod::ClampToEdge;

        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, OpenglConstantFactory::ToGLMinFilter(defaultConfig.MinFilterMethod));
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, OpenglConstantFactory::ToGLMagFilter(defaultConfig.MagFilterMethod));
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, OpenglConstantFactory::ToGLWrap(defaultConfig.WrapSMethod));
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, OpenglConstantFactory::ToGLWrap(defaultConfig.WrapTMethod));
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, OpenglConstantFactory::ToGLWrap(defaultConfig.WrapRMethod));
        glGenerateMipmap(GL_TEXTURE_CUBE_MAP);

        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);

        OpenglCubeMap* cubeMap = new OpenglCubeMap(texId);
        OpenglResourceManager::GetInstance()->InsertCubeMap(cubeMap);
        return cubeMap;
    }

    void* OpenglCubeMap::operator new(size_t size)
    {
        return OpenglResourceManager::AllocateCubeMapMemory(size);
    }

    void OpenglCubeMap::operator delete(void* memory)
    {
        OpenglResourceManager::FreeCubeMapMemory(memory);
    }
}
