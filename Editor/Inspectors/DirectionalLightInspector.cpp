#include <Editor/Inspectors/DirectionalLightInspector.hpp>

namespace Editor
{
    using CoreEngine::DirectionalLightComponent;

    void DirectionalLightInspector::Add(CoreEngine::Node& node)
    {
        node.AddComponent<DirectionalLightComponent>(CoreEngine::ColorRGBA(1.0f, 0.96f, 0.9f), 0.8f)->CastShadows = true;
    }

    void DirectionalLightInspector::Populate(PropertyBuilder& builder, const CoreEngine::Node& node)
    {
        const DirectionalLightComponent* light = node.GetComponent<DirectionalLightComponent>();
        builder.AddColour("Color", light->Color);
        builder.AddFloat("Intensity", light->Intensity, 0.1, 0.0, MaxLightIntensity, PropertyUnit::Lux);
        builder.AddBool("Cast Shadows", light->CastShadows);
        builder.AddFloat("Shadow Bias", light->ShadowBias, 0.001, 0.0, 1.0, PropertyUnit::Meter);
    }

    bool DirectionalLightInspector::Apply(CoreEngine::Node& node, const PropertyChange& change)
    {
        DirectionalLightComponent* light = node.GetComponent<DirectionalLightComponent>();
        const wxPGProperty& property = *change.FieldProperty;
        if (change.Field == "Color")
        {
            light->Color = PropertyReader::ReadColour(property);
        }
        else if (change.Field == "Intensity")
        {
            light->Intensity = PropertyReader::ReadFloat(property);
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
