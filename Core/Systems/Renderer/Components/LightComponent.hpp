#pragma once
#include <pch.h>
#include <ECS/IComponent.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <glm/glm.hpp>

namespace CoreEngine
{
    enum class LightType
    {
        Directional, // Infinitely far away (sun): only the direction matters
        Point,       // Shines in every direction from its position, fades out at Range
        Spot         // A Point light restricted to a cone around its direction
    };

    // Light of an entity, gathered every frame by the LightManager and uploaded to the shaders that declare the
    // LightBlock (ShaderUniforms.hpp), such as the built-in Phong shader.
    // Where it is comes from the entity's TransformComponent: its world position (Point, Spot) and its world forward (-Z)
    // as the direction the light travels (Directional, Spot); turn it with TransformComponent::SetForward /
    // LookAt. Without a TransformComponent the light is at the origin shining down -Z.
    struct CORE_API LightComponent : public ECS::IComponent
    {
        LightComponent() = default;

        static LightComponent MakeDirectional(const ColorRGBA& color = ColorRGBA(1.f, 1.f, 1.f), float intensity = 1.f);
        static LightComponent MakePoint(const ColorRGBA& color = ColorRGBA(1.f, 1.f, 1.f), float intensity = 1.f, float range = 10.f);
        // The cone angles are the half-angles in radians: full light inside innerConeAngle, none outside outerConeAngle.
        static LightComponent MakeSpot(float innerConeAngle, float outerConeAngle, const ColorRGBA& color = ColorRGBA(1.f, 1.f, 1.f), float intensity = 1.f, float range = 10.f);

        LightType Type = LightType::Directional;
        ColorRGBA Color = ColorRGBA(1.f, 1.f, 1.f); // Only RGB is used
        float Intensity = 1.f;                      // Scales Color
        float Range = 10.f;                         // Point, Spot: no light beyond it
        float InnerConeAngle = glm::radians(15.f);  // Spot
        float OuterConeAngle = glm::radians(25.f);  // Spot
    };
}
