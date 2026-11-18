#pragma once
#include <pch.h>
#include <glm/glm.hpp>

namespace CoreEngine
{
    // Maximum lights of each type in the LightBlock. They must match the array sizes of the LightBlock
    // declared by the shaders (Opengl/OpenglDefaultShaders.hpp); extra lights are dropped by the LightManager.
    inline constexpr int MAX_DIRECTIONAL_LIGHTS = 4;
    inline constexpr int MAX_POINT_LIGHTS = 16;
    inline constexpr int MAX_SPOT_LIGHTS = 8;

    // CPU copy of the LightBlock uniform buffer, std140 layout. Only vec4/ivec4 members, so there is no padding
    // to mirror. Colors are premultiplied by the light's intensity.
    struct DirectionalLightData
    {
        glm::vec4 Direction; // xyz: where the light travels (normalized)
        glm::vec4 Color;     // rgb
    };

    struct PointLightData
    {
        glm::vec4 PositionRange; // xyz: position, w: range
        glm::vec4 Color;         // rgb
    };

    struct SpotLightData
    {
        glm::vec4 PositionRange;     // xyz: position, w: range
        glm::vec4 DirectionCosOuter; // xyz: where the light travels (normalized), w: cos(outer cone angle)
        glm::vec4 ColorCosInner;     // rgb: color, w: cos(inner cone angle)
    };

    struct LightBlockData
    {
        glm::vec4 Ambient; // rgb: scene ambient
        glm::ivec4 Counts; // x: directional, y: point, z: spot
        DirectionalLightData Directional[MAX_DIRECTIONAL_LIGHTS];
        PointLightData Point[MAX_POINT_LIGHTS];
        SpotLightData Spot[MAX_SPOT_LIGHTS];
    };

    CORE_STATIC_ASSERT(sizeof(DirectionalLightData) == 2 * 16, "DirectionalLightData must match its std140 layout!");
    CORE_STATIC_ASSERT(sizeof(PointLightData) == 2 * 16, "PointLightData must match its std140 layout!");
    CORE_STATIC_ASSERT(sizeof(SpotLightData) == 3 * 16, "SpotLightData must match its std140 layout!");
    CORE_STATIC_ASSERT(sizeof(LightBlockData) == 2 * 16 + MAX_DIRECTIONAL_LIGHTS * 32 + MAX_POINT_LIGHTS * 32 + MAX_SPOT_LIGHTS * 48, "LightBlockData must match its std140 layout!");
}
