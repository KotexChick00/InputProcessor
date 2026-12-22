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

    // Shadow maps per frame, one for every light of the LightBlock: the directional/spot lights share the tiles of one
    // shadow atlas, the point lights the cubemaps of one array (ShadowRenderer, which only makes as many as needed).
    // MAX_SHADOW_MAPS must match the shaders' arrays.
    inline constexpr int MAX_SHADOW_MAPS = MAX_DIRECTIONAL_LIGHTS + MAX_SPOT_LIGHTS;
    inline constexpr int MAX_POINT_SHADOW_MAPS = MAX_POINT_LIGHTS;
    // No shadow map: the value of LightData's Shadow.x
    inline constexpr float NO_SHADOW_SLOT = -1.f;

    // CPU copy of the LightBlock uniform buffer, std140 layout. Only vec4/ivec4/mat4 members, so there is no padding
    // to mirror. Colors are premultiplied by the light's intensity.
    // Shadow (every light type): x: slot of its shadow map, or NO_SHADOW_SLOT; y: depth bias.
    struct DirectionalLightData
    {
        glm::vec4 Direction; // xyz: where the light travels (normalized)
        glm::vec4 Color;     // rgb
        glm::vec4 Shadow;    // x: slot in ShadowMatrices/ShadowTiles, y: bias
    };

    struct PointLightData
    {
        glm::vec4 PositionRange; // xyz: position, w: range
        glm::vec4 Color;         // rgb
        glm::vec4 Shadow;        // x: cubemap of the point shadow array, y: bias
    };

    struct SpotLightData
    {
        glm::vec4 PositionRange;     // xyz: position, w: range
        glm::vec4 DirectionCosOuter; // xyz: where the light travels (normalized), w: cos(outer cone angle)
        glm::vec4 ColorCosInner;     // rgb: color, w: cos(inner cone angle)
        glm::vec4 Shadow;            // x: slot in ShadowMatrices/ShadowTiles, y: bias
    };

    struct LightBlockData
    {
        glm::vec4 Ambient; // rgb: scene ambient
        glm::ivec4 Counts; // x: directional, y: point, z: spot, w: directional/spot shadow maps
        DirectionalLightData Directional[MAX_DIRECTIONAL_LIGHTS];
        PointLightData Point[MAX_POINT_LIGHTS];
        SpotLightData Spot[MAX_SPOT_LIGHTS];
        glm::mat4 ShadowMatrices[MAX_SHADOW_MAPS]; // World to the light's clip space, by slot
        glm::vec4 ShadowTiles[MAX_SHADOW_MAPS];    // Tile of the slot in the atlas: xy offset, zw scale (uv space)
    };

    CORE_STATIC_ASSERT(sizeof(DirectionalLightData) == 3 * 16, "DirectionalLightData must match its std140 layout!");
    CORE_STATIC_ASSERT(sizeof(PointLightData) == 3 * 16, "PointLightData must match its std140 layout!");
    CORE_STATIC_ASSERT(sizeof(SpotLightData) == 4 * 16, "SpotLightData must match its std140 layout!");
    CORE_STATIC_ASSERT(sizeof(LightBlockData) == 2 * 16 + MAX_DIRECTIONAL_LIGHTS * 48 + MAX_POINT_LIGHTS * 48 + MAX_SPOT_LIGHTS * 64 + MAX_SHADOW_MAPS * 64 + MAX_SHADOW_MAPS * 16, "LightBlockData must match its std140 layout!");
}
