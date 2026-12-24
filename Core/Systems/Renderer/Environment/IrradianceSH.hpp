#pragma once
#include <pch.h>
#include <Systems/Renderer/Resource/CubeMapLayout/CubeMapImageTypes.hpp>
#include <glm/glm.hpp>
#include <array>

namespace CoreEngine
{
    // Diffuse light of an environment infinitely far away, as nine spherical harmonics coefficients (Real-Time
    // Rendering 4, 10.6.1). They give the irradiance divided by pi: what a white matte surface facing that way reflects,
    // in the engine's convention the light of one color from every direction reflects in full. The coefficients have
    // the constants of the basis folded in, in the order 1, y, z, x, xy, yz, 3z^2 - 1, xz, x^2 - y^2 of the cubemap
    // direction (GetCubeMapDirection).
    using IrradianceSH = std::array<glm::vec3, 9>;

    // The coefficients of an environment given as cubemap faces; all zero when faces isn't valid.
    CORE_API IrradianceSH ProjectIrradiance(const CubeMapHdrFaces& faces);

    // What a matte surface facing the unit cubemap direction receives; the lit shader evaluates the same polynomial.
    CORE_API glm::vec3 EvaluateIrradiance(const IrradianceSH& coefficients, const glm::vec3& direction);
}
