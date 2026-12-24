#include <Systems/Renderer/Environment/IrradianceSH.hpp>
#include <Systems/Renderer/Resource/CubeMapLayout/EquirectangularLayoutHandler.hpp>
#include <glm/gtc/constants.hpp>
#include <cmath>

namespace CoreEngine
{
    namespace
    {
        // The nine basis functions of bands 0 to 2 without their constants, in the order of IrradianceSH
        std::array<float, 9> EvaluateBasis(const glm::vec3& d)
        {
            return {1.f, d.y, d.z, d.x, d.x * d.y, d.y * d.z, 3.f * d.z * d.z - 1.f, d.x * d.z, d.x * d.x - d.y * d.y};
        }
    }

    IrradianceSH ProjectIrradiance(const CubeMapHdrFaces& faces)
    {
        IrradianceSH coefficients{};
        if (!faces.IsValid())
        {
            return coefficients;
        }

        const float texelSize = 2.f / static_cast<float>(faces.Size);
        float totalSolidAngle = 0.f;
        for (size_t face = 0; face < CUBE_MAP_FACE_COUNT; ++face)
        {
            const float* texel = faces.Faces[face].data();
            for (int row = 0; row < faces.Size; ++row)
            {
                for (int column = 0; column < faces.Size; ++column, texel += 3)
                {
                    const glm::vec3 point = EquirectangularLayoutHandler::GetFaceDirection(
                        static_cast<CubeMapFace>(face), column, row, faces.Size
                    );
                    // A texel of the face at distance 1: its area, foreshortened and divided by the squared distance
                    const float distance2 = glm::dot(point, point);
                    const float solidAngle = texelSize * texelSize / (distance2 * std::sqrt(distance2));
                    const std::array<float, 9> basis = EvaluateBasis(point / std::sqrt(distance2));
                    const glm::vec3 radiance(texel[0], texel[1], texel[2]);
                    for (size_t index = 0; index < coefficients.size(); ++index)
                    {
                        coefficients[index] += radiance * (basis[index] * solidAngle);
                    }
                    totalSolidAngle += solidAngle;
                }
            }
        }

        // Each constant of the basis squared (once for the projection, once for the reconstruction), times the clamped
        // cosine of its band divided by pi: 1, 2/3, 1/4 (Ramamoorthi and Hanrahan)
        constexpr float PI = glm::pi<float>();
        constexpr float BAND0 = 1.f / (4.f * PI);
        constexpr float BAND1 = 2.f / 3.f * 3.f / (4.f * PI);
        constexpr float BAND2 = 1.f / 4.f * 15.f / (4.f * PI);
        const std::array<float, 9> factors = {
            BAND0, BAND1, BAND1, BAND1, BAND2, BAND2, BAND2 / 12.f, BAND2, BAND2 / 4.f};
        // The texels' solid angles add up to the sphere's only in the limit
        const float normalization = 4.f * PI / totalSolidAngle;
        for (size_t index = 0; index < coefficients.size(); ++index)
        {
            coefficients[index] *= factors[index] * normalization;
        }
        return coefficients;
    }

    glm::vec3 EvaluateIrradiance(const IrradianceSH& coefficients, const glm::vec3& direction)
    {
        const std::array<float, 9> basis = EvaluateBasis(direction);
        glm::vec3 result(0.f);
        for (size_t index = 0; index < coefficients.size(); ++index)
        {
            result += coefficients[index] * basis[index];
        }
        // The nine terms ring below zero next to a very bright light
        return glm::max(result, glm::vec3(0.f));
    }
}
