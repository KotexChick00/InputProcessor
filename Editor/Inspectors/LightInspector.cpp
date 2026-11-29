#include <Editor/Inspectors/LightInspector.hpp>
#include <algorithm>

namespace Editor
{
    using CoreEngine::LightComponent;
    using CoreEngine::LightType;

    void LightInspector::Add(CoreEngine::Node& node)
    {
        node.AddComponent<LightComponent>(LightComponent::MakePoint(CoreEngine::ColorRGBA(1.0f, 1.0f, 1.0f), 3.0f, 8.0f));
    }

    void LightInspector::Populate(PropertyBuilder& builder, const CoreEngine::Node& node)
    {
        const LightComponent* light = node.GetComponent<LightComponent>();
        builder.AddEnum("Type", {"Directional", "Point", "Spot"}, static_cast<int>(light->Type));
        builder.AddColour("Color", light->Color);
        builder.AddFloat("Intensity", light->Intensity, 0.1, 0.0, 1000.0);
        if (light->Type != LightType::Directional)
        {
            builder.AddFloat("Range", light->Range, 0.5, 0.01, 10000.0);
        }
        if (light->Type == LightType::Spot)
        {
            builder.AddFloat("Inner Angle", glm::degrees(light->InnerConeAngle), 1.0, 0.0, 89.0);
            builder.AddFloat("Outer Angle", glm::degrees(light->OuterConeAngle), 1.0, 0.0, 89.0);
        }
    }

    bool LightInspector::Apply(CoreEngine::Node& node, const PropertyChange& change)
    {
        LightComponent* light = node.GetComponent<LightComponent>();
        const wxPGProperty& property = *change.FieldProperty;
        if (change.Field == "Type")
        {
            light->Type = static_cast<LightType>(PropertyReader::ReadEnum(property));
            return true; // Range / angles appear or disappear
        }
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
        return false;
    }
}
