#include <Editor/Inspectors/PointLightInspector.hpp>

namespace Editor
{
    using CoreEngine::PointLightComponent;

    void PointLightInspector::Add(CoreEngine::Node& node)
    {
        node.AddComponent<PointLightComponent>(CoreEngine::ColorRGBA(1.0f, 1.0f, 1.0f), 3.0f, 8.0f)->CastShadows = true;
    }

    void PointLightInspector::Populate(PropertyBuilder& builder, const CoreEngine::Node& node)
    {
        const PointLightComponent* light = node.GetComponent<PointLightComponent>();
        builder.AddColour("Color", light->Color);
        builder.AddFloat("Intensity", light->Intensity, 0.1, 0.0, MaxLightIntensity, PropertyUnit::Candela);
        builder.AddFloat("Range", light->Range, 0.5, 0.01, 10000.0, PropertyUnit::Meter);
        builder.AddBool("Cast Shadows", light->CastShadows);
        builder.AddFloat("Shadow Bias", light->ShadowBias, 0.001, 0.0, 1.0);
    }

    bool PointLightInspector::Apply(CoreEngine::Node& node, const PropertyChange& change)
    {
        PointLightComponent* light = node.GetComponent<PointLightComponent>();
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
