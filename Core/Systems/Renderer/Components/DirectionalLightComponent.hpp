#pragma once
#include <pch.h>
#include <ECS/IComponent.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <glm/glm.hpp>

namespace CoreEngine
{
    // Light infinitely far away (the sun): only its direction matters. Gathered every frame by the LightManager and
    // uploaded to the shaders that declare the LightBlock (ShaderUniforms.hpp), such as the built-in Phong shader.
    // The direction it travels is the world forward (-Z) of the entity's TransformComponent; turn it with
    // TransformComponent::SetForward / LookAt. Without a TransformComponent it shines down -Z.
    struct CORE_API DirectionalLightComponent : public ECS::IComponent
    {
        explicit DirectionalLightComponent(const ColorRGBA& color = ColorRGBA(1.f, 1.f, 1.f), float intensity = 1.f)
            : Color(color)
            , Intensity(intensity)
        {
        }

        // Color times Intensity, in lux.
        CORE_FORCE_INLINE glm::vec3 GetRadiance() const { return glm::vec3(Color.Red, Color.Green, Color.Blue) * Intensity; }

        ColorRGBA Color;          // Only RGB is used
        float Intensity;          // Lux (lx), the illuminance of a surface facing the light, as glTF: 1 lx shows a white surface as white
        bool CastShadows = false; // Gets a tile of the shadow atlas (LightManager::BuildLightBlock)
        float ShadowBias = 0.01f; // Meters, against shadow acne (plus a normal offset growing with the filter at a grazing angle)
    };
}
