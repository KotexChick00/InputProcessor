#include <Systems/Renderer/Environment/BrdfLut.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace CoreEngine
{
    namespace
    {
        // The bits of index mirrored around the binary point: with index / count, the Hammersley points
        double RadicalInverse(std::uint32_t index)
        {
            index = (index << 16u) | (index >> 16u);
            index = ((index & 0x55555555u) << 1u) | ((index & 0xAAAAAAAAu) >> 1u);
            index = ((index & 0x33333333u) << 2u) | ((index & 0xCCCCCCCCu) >> 2u);
            index = ((index & 0x0F0F0F0Fu) << 4u) | ((index & 0xF0F0F0F0u) >> 4u);
            index = ((index & 0x00FF00FFu) << 8u) | ((index & 0xFF00FF00u) >> 8u);
            return static_cast<double>(index) * 2.3283064365386963e-10; // / 2^32
        }
    }

    // Importance sampling of the GGX distribution, as in Karis, "Real Shading in Unreal Engine 4" (2013), with the
    // visibility term of the lit shader.
    glm::vec2 IntegrateBrdf(float cosView, float roughness, unsigned int sampleCount)
    {
        const double cosV = std::clamp(static_cast<double>(cosView), 1e-4, 1.0);
        const double alpha2 = std::pow(static_cast<double>(roughness), 4.0);
        const double sinV = std::sqrt(1.0 - cosV * cosV); // The view lies in the xz plane, the normal is z

        double scale = 0.0;
        double bias = 0.0;
        for (std::uint32_t index = 0; index < sampleCount; ++index)
        {
            const double u = (index + 0.5) / sampleCount;
            const double v = RadicalInverse(index);
            // A half vector distributed like D(h) (n.h)
            const double phi = glm::two_pi<double>() * u;
            const double cosH = std::sqrt((1.0 - v) / (1.0 + (alpha2 - 1.0) * v));
            const double sinH = std::sqrt(std::max(0.0, 1.0 - cosH * cosH));
            const double viewHalf = sinV * sinH * std::cos(phi) + cosV * cosH;
            const double cosL = 2.0 * viewHalf * cosH - cosV; // The view mirrored about the half vector
            if (cosL <= 0.0 || viewHalf <= 0.0)
            {
                continue;
            }
            const double visibility = 0.5 /
                (cosL * std::sqrt(alpha2 + cosV * cosV * (1.0 - alpha2)) +
                 cosV * std::sqrt(alpha2 + cosL * cosL * (1.0 - alpha2)));
            // BRDF without Fresnel times n.l, divided by the density of l: D cancels
            const double weight = visibility * 4.0 * cosL * viewHalf / cosH;
            const double grazing = std::pow(1.0 - viewHalf, 5.0);
            scale += weight * (1.0 - grazing);
            bias += weight * grazing;
        }
        return glm::vec2(static_cast<float>(scale / sampleCount), static_cast<float>(bias / sampleCount));
    }

    std::vector<float> CreateBrdfLut(unsigned int size, unsigned int sampleCount)
    {
        std::vector<float> table;
        table.reserve(static_cast<size_t>(size) * size * 2);
        for (unsigned int row = 0; row < size; ++row)
        {
            const float roughness = (static_cast<float>(row) + 0.5f) / static_cast<float>(size);
            for (unsigned int column = 0; column < size; ++column)
            {
                const float cosView = (static_cast<float>(column) + 0.5f) / static_cast<float>(size);
                const glm::vec2 value = IntegrateBrdf(cosView, roughness, sampleCount);
                table.push_back(value.x);
                table.push_back(value.y);
            }
        }
        return table;
    }
}
