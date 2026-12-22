#include <Editor/Inspectors/SpotLightInspector.hpp>
#include <algorithm>

namespace Editor
{
    using CoreEngine::SpotLightComponent;

    void SpotLightInspector::Add(CoreEngine::Node& node)
    {
        node.AddComponent<SpotLightComponent>(glm::radians(15.0f), glm::radians(25.0f), CoreEngine::ColorRGBA(1.0f, 1.0f, 1.0f), 10.0f, 12.0f)->CastShadows = true;
    }

    void SpotLightInspector::Populate(PropertyBuilder& builder, const CoreEngine::Node& node)
    {
        const SpotLightComponent* light = node.GetComponent<SpotLightComponent>();
        builder.AddColour("Color", light->Color);
        builder.AddFloat("Intensity", light->Intensity, 0.1, 0.0, MaxLightIntensity, PropertyUnit::Candela);
        builder.AddFloat("Range", light->Range, 0.5, 0.01, 10000.0, PropertyUnit::Meter);
        builder.AddFloat("Inner Angle", glm::degrees(light->InnerConeAngle), 1.0, 0.0, 89.0, PropertyUnit::Degree);
        builder.AddFloat("Outer Angle", glm::degrees(light->OuterConeAngle), 1.0, 0.0, 89.0, PropertyUnit::Degree);
        builder.AddBool("Cast Shadows", light->CastShadows);
        builder.AddFloat("Shadow Bias", light->ShadowBias, 0.001, 0.0, 1.0);
    }

    bool SpotLightInspector::Apply(CoreEngine::Node& node, const PropertyChange& change)
    {
        SpotLightComponent* light = node.GetComponent<SpotLightComponent>();
        const wxPGProperty& property = *change.FieldProperty;
        if (change.Field == "Color")
        {
            light->Color = PropertyReader::ReadColour(property);
        }
        else if (change.Field == "Intensity")
        {
            light->Intensity = PropertyReader::ReadFloat(property);
        }
        else if (change.Field == "Range")
        {
            light->Range = PropertyReader::ReadFloat(property);
        }
        else if (change.Field == "Inner Angle")
        {
            light->InnerConeAngle = glm::radians(PropertyReader::ReadFloat(property));
            const bool clamped = light->OuterConeAngle < light->InnerConeAngle;
            light->OuterConeAngle = std::max(light->OuterConeAngle, light->InnerConeAngle);
            return clamped; // Show the outer angle that followed
        }
        else if (change.Field == "Outer Angle")
        {
            light->OuterConeAngle = glm::radians(PropertyReader::ReadFloat(property));
            const bool clamped = light->InnerConeAngle > light->OuterConeAngle;
            light->InnerConeAngle = std::min(light->InnerConeAngle, light->OuterConeAngle);
            return clamped;
        }
        else if (change.Field == "Cast Shadows")
        {
            light->CastShadows = PropertyReader::ReadBool(property);
        }
        else if (change.Field == "Shadow Bias")
        {
            light->ShadowBias = PropertyReader::ReadFloat(property);
        }
        return false;
    }
}
