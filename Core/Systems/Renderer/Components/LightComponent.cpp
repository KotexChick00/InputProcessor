#include <Systems/Renderer/Components/LightComponent.hpp>

namespace CoreEngine
{
    LightComponent LightComponent::MakeDirectional(const ColorRGBA& color, float intensity)
    {
        LightComponent light;
        light.Type = LightType::Directional;
        light.Color = color;
        light.Intensity = intensity;
        return light;
    }

    LightComponent LightComponent::MakePoint(const ColorRGBA& color, float intensity, float range)
    {
        LightComponent light;
        light.Type = LightType::Point;
        light.Color = color;
        light.Intensity = intensity;
        light.Range = range;
        return light;
    }

    LightComponent LightComponent::MakeSpot(float innerConeAngle, float outerConeAngle, const ColorRGBA& color, float intensity, float range)
    {
        LightComponent light;
        light.Type = LightType::Spot;
        light.InnerConeAngle = innerConeAngle;
        light.OuterConeAngle = outerConeAngle;
        light.Color = color;
        light.Intensity = intensity;
        light.Range = range;
        return light;
    }
}
