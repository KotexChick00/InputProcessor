#pragma once
#include <pch.h>
#include <glm/glm.hpp>
#include <vector>

namespace CoreEngine
{
    // The second integral of the split-sum approximation (Real-Time Rendering 4, 10.5.2): how much of a light of one
    // color from every direction the specular term of the PBR shader reflects. For a Fresnel reflectance F0 at normal
    // incidence it is F0 * x + y. cosView is the cosine between the normal and the view direction (0..1].
    CORE_API glm::vec2 IntegrateBrdf(float cosView, float roughness, unsigned int sampleCount);

    // IntegrateBrdf at the texel centers of a size x size table, x and y per texel: columns go with cosView, rows
    // with roughness.
    CORE_API std::vector<float> CreateBrdfLut(unsigned int size, unsigned int sampleCount);
}
