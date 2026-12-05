#include <Systems/Renderer/Resource/CubeMapLayout/EquirectangularLayoutHandler.hpp>
#include <Systems/Renderer/Resource/BaseResourceManager.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace CoreEngine
{
    glm::vec3 EquirectangularLayoutHandler::GetFaceDirection(CubeMapFace face, int column, int row, int size)
    {
        // Texel center in [-1, 1], u to the right, v downwards
        const float u = 2.f * (static_cast<float>(column) + 0.5f) / static_cast<float>(size) - 1.f;
        const float v = 2.f * (static_cast<float>(row) + 0.5f) / static_cast<float>(size) - 1.f;

        switch (face)
        {
        case CubeMapFace::PositiveX: return glm::vec3(1.f, -v, -u);
        case CubeMapFace::NegativeX: return glm::vec3(-1.f, -v, u);
        case CubeMapFace::PositiveY: return glm::vec3(u, 1.f, v);
        case CubeMapFace::NegativeY: return glm::vec3(u, -1.f, -v);
        case CubeMapFace::PositiveZ: return glm::vec3(u, -v, 1.f);
        case CubeMapFace::NegativeZ: return glm::vec3(-u, -v, -1.f);
        default:                     return glm::vec3(0.f, 0.f, 1.f);
        }
    }

    bool EquirectangularLayoutHandler::CanHandle(const CubeMapSourceImage& image) const
    {
        // 2:1, allowing a pixel of rounding
        return image.Width >= 4 && std::abs(image.Width - 2 * image.Height) <= 2;
    }

    ICubeMap* EquirectangularLayoutHandler::Create(const CubeMapSourceImage& image, BaseResourceManager& resources) const
    {
        const int size = image.Width / 4;
        const size_t channels = static_cast<size_t>(image.Channels);

        CubeMapFaceImages faces;
        faces.Size = size;
        faces.Channels = image.Channels;
        for (size_t faceIndex = 0; faceIndex < CUBE_MAP_FACE_COUNT; ++faceIndex)
        {
            std::vector<unsigned char>& face = faces.Faces[faceIndex];
            face.resize(static_cast<size_t>(size) * static_cast<size_t>(size) * channels);
            for (int row = 0; row < size; ++row)
            {
                for (int column = 0; column < size; ++column)
                {
                    // The panorama is in world directions: the texel shows the world direction the skybox samples it
                    // from (GetCubeMapDirection), so a panorama and a cross of the same sky give the same faces.
                    const glm::vec3 direction = GetFaceDirection(static_cast<CubeMapFace>(faceIndex), column, row, size);
                    Sample(image, GetCubeMapDirection(direction), face.data() + (static_cast<size_t>(row) * static_cast<size_t>(size) + static_cast<size_t>(column)) * channels);
                }
            }
        }
        return resources.CreateCubeMapFromFaces(faces);
    }

    void EquirectangularLayoutHandler::Sample(const CubeMapSourceImage& image, const glm::vec3& direction, unsigned char* output)
    {
        const glm::vec3 unit = glm::normalize(direction);
        // Longitude around +Y (0 at +X, growing towards +Z), latitude from the horizon
        const float longitude = std::atan2(unit.z, unit.x);
        const float latitude = std::asin(std::clamp(unit.y, -1.f, 1.f));
        const float u = 0.5f + longitude / glm::two_pi<float>();
        const float v = 0.5f - latitude / glm::pi<float>();

        // Pixel coordinates of the sample, between texel centers
        const float x = u * static_cast<float>(image.Width) - 0.5f;
        const float y = std::clamp(v * static_cast<float>(image.Height) - 0.5f, 0.f, static_cast<float>(image.Height - 1));
        const int x0 = static_cast<int>(std::floor(x));
        const int y0 = static_cast<int>(std::floor(y));
        const float fractionX = x - static_cast<float>(x0);
        const float fractionY = y - static_cast<float>(y0);

        // Wraps horizontally (the panorama goes all the way round), clamps vertically
        const int left = ((x0 % image.Width) + image.Width) % image.Width;
        const int right = (left + 1) % image.Width;
        const int top = y0;
        const int bottom = std::min(y0 + 1, image.Height - 1);

        const size_t channels = static_cast<size_t>(image.Channels);
        auto texel = [&image, channels](int column, int row) {
            return image.Pixels + (static_cast<size_t>(row) * static_cast<size_t>(image.Width) + static_cast<size_t>(column)) * channels;
        };
        const unsigned char* topLeft = texel(left, top);
        const unsigned char* topRight = texel(right, top);
        const unsigned char* bottomLeft = texel(left, bottom);
        const unsigned char* bottomRight = texel(right, bottom);

        for (size_t channel = 0; channel < channels; ++channel)
        {
            const float upper = topLeft[channel] + (topRight[channel] - topLeft[channel]) * fractionX;
            const float lower = bottomLeft[channel] + (bottomRight[channel] - bottomLeft[channel]) * fractionX;
            const float value = upper + (lower - upper) * fractionY;
            output[channel] = static_cast<unsigned char>(std::clamp(value + 0.5f, 0.f, 255.f));
        }
    }
}
