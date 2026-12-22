#pragma once
#include <pch.h>
#include <ECS/IComponent.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <glm/glm.hpp>

namespace CoreEngine
{
    // Light that shines in every direction from its position and fades out at Range. Gathered every frame by the
    // LightManager and uploaded to the shaders that declare the LightBlock (ShaderUniforms.hpp).
    // Its position is the world position of the entity's TransformComponent (the origin without one).
    struct CORE_API PointLightComponent : public ECS::IComponent
    {
        explicit PointLightComponent(const ColorRGBA& color = ColorRGBA(1.f, 1.f, 1.f), float intensity = 1.f, float range = 10.f)
            : Color(color)
            , Intensity(intensity)
            , Range(range)
        {
        }

        // Color times Intensity, in candela.
        CORE_FORCE_INLINE glm::vec3 GetRadiance() const { return glm::vec3(Color.Red, Color.Green, Color.Blue) * Intensity; }

        ColorRGBA Color;           // Only RGB is used
        float Intensity;           // Candela (cd), as glTF: I / d^2 lux at d meters
        float Range;               // Meters, no light beyond it
        bool CastShadows = false;  // Gets a shadow cubemap (LightManager::BuildLightBlock)
        float ShadowBias = 0.005f; // Fraction of the distance to the light, against shadow acne (plus a normal offset growing with the filter at a grazing angle)
    };
}
