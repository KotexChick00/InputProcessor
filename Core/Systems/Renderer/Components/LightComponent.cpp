#include <Systems/Renderer/Components/LightComponent.hpp>

namespace CoreEngine
{
    LightComponent LightComponent::MakeDirectional(const glm::vec3& direction, const ColorRGBA& color, float intensity)
    {
        LightComponent light;
        light.Type = LightType::Directional;
        light.Direction = direction;
        light.Color = color;
        light.Intensity = intensity;
        return light;
    }

    LightComponent LightComponent::MakePoint(const glm::vec3& position, const ColorRGBA& color, float intensity, float range)
    {
        LightComponent light;
        light.Type = LightType::Point;
        light.Position = position;
        light.Color = color;
        light.Intensity = intensity;
        light.Range = range;
        return light;
    }

    LightComponent LightComponent::MakeSpot(const glm::vec3& position, const glm::vec3& direction, float innerConeAngle, float outerConeAngle, const ColorRGBA& color, float intensity, float range)
    {
        LightComponent light;
        light.Type = LightType::Spot;
        light.Position = position;
        light.Direction = direction;
        light.InnerConeAngle = innerConeAngle;
        light.OuterConeAngle = outerConeAngle;
        light.Color = color;
        light.Intensity = intensity;
        light.Range = range;
        return light;
    }
}
