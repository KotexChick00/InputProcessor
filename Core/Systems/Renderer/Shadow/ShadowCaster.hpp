#pragma once
#include <pch.h>
#include <Systems/Renderer/LightData.hpp>
#include <glm/glm.hpp>

namespace CoreEngine
{
    enum class ShadowCasterType
    {
        Directional,
        Spot,
        Point
    };

    // A light that got a shadow map this frame (LightManager::BuildLightBlock), as the ShadowRenderer needs it.
    struct ShadowCaster
    {
        ShadowCasterType Type = ShadowCasterType::Directional;
        glm::vec3 Position = glm::vec3(0.f);
        glm::vec3 Direction = glm::vec3(0.f, 0.f, -1.f); // Where the light travels (normalized), unused by a point light
        float OuterConeAngle = 0.f;                      // Spot only, half-angle in radians
        float Range = 0.f;                               // Spot and point
        int TileCount = 1;                               // Directional: its cascades, in the tiles from Slot on
        int Slot = 0;                                    // Directional/spot: tile of the shadow atlas (< MAX_SHADOW_MAPS); point: cubemap (< MAX_POINT_SHADOW_MAPS)
    };

    // The shadow casters of one frame: fixed arrays, no allocation.
    struct ShadowCasterList
    {
        ShadowCaster Maps[MAX_SHADOW_MAPS];            // Directional/spot, one per light, in slot order
        ShadowCaster PointMaps[MAX_POINT_SHADOW_MAPS]; // Point, by slot
        int MapCount = 0;
        int PointMapCount = 0;
        int TileCount = 0; // Atlas tiles of the Maps: a directional light has one per cascade

        CORE_FORCE_INLINE bool Empty() const { return MapCount == 0 && PointMapCount == 0; }
        CORE_FORCE_INLINE void Clear()
        {
            MapCount = 0;
            PointMapCount = 0;
            TileCount = 0;
        }
    };
}
