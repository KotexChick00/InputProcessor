#include <Systems/Renderer/Opengl/OpenglCubeMap.hpp>
#include <Systems/Renderer/Opengl/OpenglResourceManager.hpp>
#include <Systems/Renderer/Opengl/OpenglConstantFactory.hpp>
#include <Systems/Renderer/ShaderUniforms.hpp>
#include <Logger/Logger.hpp>
#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <cmath>

#include <stb_image.h>

namespace CoreEngine
{

    // --- Constructor / Destructor ---
    namespace
    {
        constexpr int FILTERED_SIZE = 128; // Its levels go from 128 to 8 texels
        constexpr int FILTER_SAMPLE_COUNT = 512;
        constexpr float LARGEST_HALF_FLOAT = 65000.f; // A brighter texel would be stored as infinity

        // Mip levels of a face of size x size texels
        int CountLevels(int size)
        {
            int count = 1;
            for (; size > 1; size /= 2)
            {
                ++count;
            }
            return count;
        }

        void SetClampedSampling(GLint minFilter)
        {
            glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, minFilter);
            glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        }
    }

    OpenglCubeMap::OpenglCubeMap(GLuint cubemap, int size, int levelCount, int channels, bool isLinear)
        : mCubemapId(cubemap)
        , mSize(size)
        , mLevelCount(levelCount)
        , mChannels(channels)
        , mIsLinear(isLinear)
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

    bool OpenglCubeMap::IsLinear() const
    {
        return mIsLinear;
    }

    bool OpenglCubeMap::ReadFaces(unsigned int maxSize, CubeMapHdrFaces& faces) const
    {
        if (mCubemapId == 0)
        {
            return false;
        }

        int level = 0;
        int size = mSize;
        while (size > static_cast<int>(maxSize) && level + 1 < mLevelCount)
        {
            size = std::max(size / 2, 1);
            ++level;
        }

        faces.Size = size;
        glBindTexture(GL_TEXTURE_CUBE_MAP, mCubemapId);
        for (size_t faceIndex = 0; faceIndex < CUBE_MAP_FACE_COUNT; ++faceIndex)
        {
            std::vector<float>& face = faces.Faces[faceIndex];
            face.resize(static_cast<size_t>(size) * static_cast<size_t>(size) * 3);
            const GLenum target = GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(faceIndex);
            glGetTexImage(target, level, GL_RGB, GL_FLOAT, face.data());
            if (mIsLinear)
            {
                continue;
            }
            for (size_t texel = 0; texel < face.size(); texel += 3)
            {
                for (size_t channel = 0; channel < 3; ++channel)
                {
                    // Grey is shown by every channel through the swizzle, which reading the image doesn't apply
                    const float displayed = face[texel + (mChannels == 1 ? 0 : channel)];
                    face[texel + channel] = std::pow(displayed, 2.2f);
                }
            }
        }
        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
        return true;
    }

    OpenglCubeMap* OpenglCubeMap::FromHdrFaces(const CubeMapHdrFaces& faces)
    {
        if (!faces.IsValid())
        {
            IP_ENGINE_ERROR("Cannot create a cubemap from invalid faces (size {})", faces.Size);
            return nullptr;
        }

        GLuint texId = 0;
        glGenTextures(1, &texId);
        glBindTexture(GL_TEXTURE_CUBE_MAP, texId);
        std::vector<float> clamped;
        for (size_t faceIndex = 0; faceIndex < CUBE_MAP_FACE_COUNT; ++faceIndex)
        {
            clamped = faces.Faces[faceIndex];
            for (float& value : clamped)
            {
                value = std::min(value, LARGEST_HALF_FLOAT);
            }
            const GLenum target = GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(faceIndex);
            glTexImage2D(target, 0, GL_RGBA16F, faces.Size, faces.Size, 0, GL_RGB, GL_FLOAT, clamped.data());
        }
        SetClampedSampling(GL_LINEAR_MIPMAP_LINEAR);
        glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);

        auto* cubeMap = new OpenglCubeMap(texId, faces.Size, CountLevels(faces.Size), 3, true);
        OpenglResourceManager::GetInstance()->InsertCubeMap(cubeMap);
        return cubeMap;
    }

    OpenglCubeMap* OpenglCubeMap::CreatePrefiltered(const ICubeMap& source, IShader& filterShader)
    {
        const GLuint sourceId = source.GetCubeMapId();
        GLint sourceSize = 0;
        glBindTexture(GL_TEXTURE_CUBE_MAP, sourceId);
        glGetTexLevelParameteriv(GL_TEXTURE_CUBE_MAP_POSITIVE_X, 0, GL_TEXTURE_WIDTH, &sourceSize);
        if (sourceSize <= 0)
        {
            IP_ENGINE_ERROR("Cannot filter an invalid cubemap (ID: {})", sourceId);
            return nullptr;
        }

        GLuint texId = 0;
        glGenTextures(1, &texId);
        glBindTexture(GL_TEXTURE_CUBE_MAP, texId);
        for (int level = 0; level < PREFILTERED_LEVEL_COUNT; ++level)
        {
            const int size = FILTERED_SIZE >> level;
            for (size_t faceIndex = 0; faceIndex < CUBE_MAP_FACE_COUNT; ++faceIndex)
            {
                const GLenum target = GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(faceIndex);
                glTexImage2D(target, level, GL_RGBA16F, size, size, 0, GL_RGBA, GL_FLOAT, nullptr);
            }
        }
        SetClampedSampling(GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAX_LEVEL, PREFILTERED_LEVEL_COUNT - 1);

        // The draws here leave the renderer's state as they found it
        GLint previousFrameBuffer = 0;
        GLint previousReadFrameBuffer = 0;
        GLint previousViewport[4] = {};
        GLint previousProgram = 0;
        GLint previousVertexArray = 0;
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previousFrameBuffer);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previousReadFrameBuffer);
        glGetIntegerv(GL_VIEWPORT, previousViewport);
        glGetIntegerv(GL_CURRENT_PROGRAM, &previousProgram);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousVertexArray);
        constexpr std::array<GLenum, 5> TESTS = {
            GL_DEPTH_TEST, GL_CULL_FACE, GL_BLEND, GL_SCISSOR_TEST, GL_STENCIL_TEST};
        std::array<GLboolean, 5> wasEnabled{};
        for (size_t index = 0; index < TESTS.size(); ++index)
        {
            wasEnabled[index] = glIsEnabled(TESTS[index]);
            glDisable(TESTS[index]);
        }

        GLuint frameBuffer = 0;
        GLuint vertexArray = 0; // The triangle has no attributes, the core profile still asks for one
        glGenFramebuffers(1, &frameBuffer);
        glGenVertexArrays(1, &vertexArray);
        glBindFramebuffer(GL_FRAMEBUFFER, frameBuffer);
        glBindVertexArray(vertexArray);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_CUBE_MAP, sourceId);

        filterShader.Use();
        filterShader.SetUniform1i("uSource", 0);
        filterShader.SetUniform1i("uSourceLinear", source.IsLinear() ? 1 : 0);
        filterShader.SetUniform1f("uSourceSize", static_cast<float>(sourceSize));
        const float sizeRatio = static_cast<float>(sourceSize) / static_cast<float>(FILTERED_SIZE);
        filterShader.SetUniform1f("uMirrorLevel", std::max(std::log2(sizeRatio), 0.f));
        filterShader.SetUniform1i("uSampleCount", FILTER_SAMPLE_COUNT);
        bool isComplete = true;
        for (int level = 0; level < PREFILTERED_LEVEL_COUNT && isComplete; ++level)
        {
            glViewport(0, 0, FILTERED_SIZE >> level, FILTERED_SIZE >> level);
            filterShader.SetUniform1f(
                "uRoughness", static_cast<float>(level) / static_cast<float>(PREFILTERED_LEVEL_COUNT - 1)
            );
            for (size_t faceIndex = 0; faceIndex < CUBE_MAP_FACE_COUNT && isComplete; ++faceIndex)
            {
                const GLenum target = GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(faceIndex);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, target, texId, level);
                isComplete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
                if (isComplete)
                {
                    filterShader.SetUniform1i("uFace", static_cast<int>(faceIndex));
                    glDrawArrays(GL_TRIANGLES, 0, 3);
                }
            }
        }

        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(previousFrameBuffer));
        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(previousReadFrameBuffer));
        glViewport(previousViewport[0], previousViewport[1], previousViewport[2], previousViewport[3]);
        glUseProgram(static_cast<GLuint>(previousProgram));
        glBindVertexArray(static_cast<GLuint>(previousVertexArray));
        for (size_t index = 0; index < TESTS.size(); ++index)
        {
            if (wasEnabled[index] == GL_TRUE)
            {
                glEnable(TESTS[index]);
            }
        }
        glDeleteVertexArrays(1, &vertexArray);
        glDeleteFramebuffers(1, &frameBuffer);
        if (!isComplete)
        {
            IP_ENGINE_ERROR("Failed to create complete framebuffer (filtered environment)");
            glDeleteTextures(1, &texId);
            return nullptr;
        }

        auto* cubeMap = new OpenglCubeMap(texId, FILTERED_SIZE, PREFILTERED_LEVEL_COUNT, 4, true);
        OpenglResourceManager::GetInstance()->InsertCubeMap(cubeMap);
        return cubeMap;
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

        auto* cubeMap = new OpenglCubeMap(texId, faces.Size, CountLevels(faces.Size), faces.Channels, false);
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
