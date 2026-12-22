#pragma once
#include <pch.h>
#include <ECS/IComponent.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <glm/glm.hpp>

namespace CoreEngine
{
    // A point light restricted to a cone around its direction. Gathered every frame by the LightManager and uploaded
    // to the shaders that declare the LightBlock (ShaderUniforms.hpp).
    // Its position and direction are the world position and forward (-Z) of the entity's TransformComponent; turn it
    // with TransformComponent::SetForward / LookAt. Without a TransformComponent it is at the origin shining down -Z.
    struct CORE_API SpotLightComponent : public ECS::IComponent
    {
        // The cone angles are the half-angles in radians: full light inside innerConeAngle, none outside outerConeAngle.
        explicit SpotLightComponent(float innerConeAngle = glm::radians(15.f), float outerConeAngle = glm::radians(25.f), const ColorRGBA& color = ColorRGBA(1.f, 1.f, 1.f), float intensity = 1.f, float range = 10.f)
            : Color(color)
            , Intensity(intensity)
            , Range(range)
            , InnerConeAngle(innerConeAngle)
            , OuterConeAngle(outerConeAngle)
        {
        }

        // Color times Intensity, in candela.
        CORE_FORCE_INLINE glm::vec3 GetRadiance() const { return glm::vec3(Color.Red, Color.Green, Color.Blue) * Intensity; }

        ColorRGBA Color;           // Only RGB is used
        float Intensity;           // Candela (cd) inside the inner cone, as glTF: I / d^2 lux at d meters
        float Range;               // Meters, no light beyond it
        float InnerConeAngle;      // Half-angle (radians) of full light
        float OuterConeAngle;      // Half-angle (radians) beyond which there is no light
        bool CastShadows = false;  // Gets a tile of the shadow atlas (LightManager::BuildLightBlock)
        float ShadowBias = 0.005f; // Fraction of the distance to the light, against shadow acne (plus a normal offset growing with the filter at a grazing angle)
    };
}
