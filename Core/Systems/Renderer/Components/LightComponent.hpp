#pragma once
#include <pch.h>
#include <ECS/IComponent.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <glm/glm.hpp>

namespace CoreEngine
{
    enum class LightType
    {
        Directional, // Infinitely far away (sun): only Direction
        Point,       // Shines in every direction from Position, fades out at Range
        Spot         // A Point light restricted to a cone around Direction
    };

    // Light of an entity, gathered every frame by the LightManager and uploaded to the shaders that declare the
    // LightBlock (ShaderUniforms.hpp), such as the built-in Phong shader.
    // The light keeps its own position and direction (there is no transform component yet).
    struct CORE_API LightComponent : public ECS::IComponent
    {
        LightComponent() = default;

        static LightComponent MakeDirectional(const glm::vec3& direction, const ColorRGBA& color = ColorRGBA(1.f, 1.f, 1.f), float intensity = 1.f);
        static LightComponent MakePoint(const glm::vec3& position, const ColorRGBA& color = ColorRGBA(1.f, 1.f, 1.f), float intensity = 1.f, float range = 10.f);
        // The cone angles are the half-angles in radians: full light inside innerConeAngle, none outside outerConeAngle.
        static LightComponent MakeSpot(const glm::vec3& position, const glm::vec3& direction, float innerConeAngle, float outerConeAngle, const ColorRGBA& color = ColorRGBA(1.f, 1.f, 1.f), float intensity = 1.f, float range = 10.f);

        LightType Type = LightType::Directional;
        ColorRGBA Color = ColorRGBA(1.f, 1.f, 1.f);      // Only RGB is used
        float Intensity = 1.f;                           // Scales Color
        glm::vec3 Position = glm::vec3(0.f);             // Point, Spot (world space)
        glm::vec3 Direction = glm::vec3(0.f, -1.f, 0.f); // Directional, Spot: where the light travels (normalized when uploaded)
        float Range = 10.f;                              // Point, Spot: no light beyond it
        float InnerConeAngle = glm::radians(15.f);       // Spot
        float OuterConeAngle = glm::radians(25.f);       // Spot
    };
}
